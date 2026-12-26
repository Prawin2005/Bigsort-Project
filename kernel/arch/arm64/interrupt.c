#include <stdint.h>
#include "interrupt.h"
#include "exception.h"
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

void timer_interrupt_handler(void)
{
    kernel_ticks++;

    uart_puts("[R-OS] Timer tick: ");
    uart_put_u64((uint64_t)kernel_ticks);
    uart_puts("\n");

    uart_puts("[R-OS] Timer handler executed\n");

    timer_rearm();
    uart_puts("[R-OS] Timer rearmed\n");
}

void ros_irq_handler(struct trap_frame *tf)
{
    unsigned int raw_iar;
    unsigned int irq_id;

    exception_verify_stack_once(tf, "IRQ");

    raw_iar = gic_acknowledge();
    irq_id = raw_iar & 0x3FFU;

    if (irq_id >= GIC_SPURIOUS_MIN) {
        return;
    }

    uart_puts("[R-OS] IRQ received\n");
    uart_puts("[R-OS] Interrupt ID: ");
    uart_put_u64((uint64_t)irq_id);
    uart_puts("\n");

    if (irq_id == GIC_TIMER_PPI_ID) {
        timer_interrupt_handler();
    } else {
        uart_puts("[R-OS] Unhandled IRQ ID ignored safely\n");
    }

    gic_end_interrupt(raw_iar);
    uart_puts("[R-OS] Interrupt acknowledged\n");
    uart_puts("[R-OS] Returning from IRQ\n");
}
