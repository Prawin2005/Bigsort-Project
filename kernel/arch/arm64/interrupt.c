#include <stdint.h>
#include "interrupt.h"
#include "exception.h"
#include "scheduler.h"
#include "gic.h"
#include "timer.h"
#include "uart.h"

volatile unsigned long kernel_ticks = 0UL;

void enable_irq(void)
{
    /* Clear only the IRQ mask bit (bit 1) in DAIF; keep D, A, F masked. */
    __asm__ volatile("msr daifclr, #2" ::: "memory");
    __asm__ volatile("isb");
}

void disable_irq(void)
{
    /* Set only the IRQ mask bit (bit 1) in DAIF. */
    __asm__ volatile("msr daifset, #2" ::: "memory");
    __asm__ volatile("isb");
}

uint64_t irq_save_disable(void)
{
    uint64_t daif;
    __asm__ volatile("mrs %0, DAIF" : "=r"(daif));
    __asm__ volatile("msr daifset, #2" ::: "memory");
    __asm__ volatile("isb");
    return daif;
}

void irq_restore(uint64_t saved_daif)
{
    if ((saved_daif & (1ULL << 7)) == 0ULL) {
        enable_irq();
    }
}

void timer_interrupt_handler(void)
{
    kernel_ticks++;

    if (!scheduler_preempt_active()) {
        uart_puts("[R-OS] Timer tick: ");
        uart_put_u64((uint64_t)kernel_ticks);
        uart_puts("\n");

        uart_puts("[R-OS] Timer handler executed\n");
    }

    timer_rearm();
    if (!scheduler_preempt_active()) {
        uart_puts("[R-OS] Timer rearmed\n");
    }
}

void ros_irq_handler(struct trap_frame *tf)
{
    unsigned int raw_iar;
    unsigned int irq_id;
    int preempt = scheduler_preempt_active();

    if (!preempt) {
        exception_verify_stack_once(tf, "IRQ");
    } else if (!exception_on_exc_stack((uint64_t)(uintptr_t)tf) ||
               (((uint64_t)(uintptr_t)tf) & 0xFULL) != 0ULL) {
        uart_puts("[R-OS] ERROR: Exception stack invalid during preemptive IRQ\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    raw_iar = gic_acknowledge();
    irq_id = raw_iar & 0x3FFU;

    if (irq_id >= GIC_SPURIOUS_MIN) {
        return;
    }

    if (!preempt) {
        uart_puts("[R-OS] IRQ received\n");
        uart_puts("[R-OS] Interrupt ID: ");
        uart_put_u64((uint64_t)irq_id);
        uart_puts("\n");
    }

    if (irq_id == GIC_TIMER_PPI_ID) {
        timer_interrupt_handler();
    } else if (!preempt) {
        uart_puts("[R-OS] Unhandled IRQ ID ignored safely\n");
    }

    /* Acknowledge EOI BEFORE any preemptive context switch modifies *tf. */
    gic_end_interrupt(raw_iar);

    if (!preempt) {
        uart_puts("[R-OS] Interrupt acknowledged\n");
        uart_puts("[R-OS] Returning from IRQ\n");
    } else if (irq_id == GIC_TIMER_PPI_ID) {
        scheduler_irq_tick(tf);
    }
}
