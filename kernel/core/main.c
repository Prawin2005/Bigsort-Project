#include <stdint.h>
#include "uart.h"
#include "exception.h"
#include "gic.h"
#include "timer.h"
#include "interrupt.h"

void ros_kernel_main(void)
{
    uint64_t raw_el = exception_read_current_el();
    uint64_t el     = (raw_el >> 2) & 0x3ULL;

    uart_puts("[R-OS][KERNEL] Kernel startup reached\n");
    uart_puts("[R-OS][KERNEL] ARM64 execution confirmed\n");
    uart_puts("[R-OS][KERNEL] Current EL: ");
    uart_put_u64(el);
    uart_puts(" (CurrentEL=");
    uart_put_hex64(raw_el);
    uart_puts(")\n");

    if (el != 1ULL) {
        uart_puts("[R-OS][KERNEL] ERROR: Expected EL1 for current vector/timer setup; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Test A: Install AArch64 EL1 exception vector table. */
    exception_init();

    /* Tests B & C: Configure GICv2 + ARM Generic Virtual Timer, verify 3 ticks & return. */
    gic_init();
    timer_init();
    enable_irq();
    uart_puts("[R-OS] IRQ enabled\n");

    uart_puts("[R-OS] Kernel execution started\n");

    unsigned long seen_ticks = 0UL;
    while (seen_ticks < 3UL) {
        if (kernel_ticks == seen_ticks) {
            __asm__ volatile("wfi");
        }
        while (seen_ticks < kernel_ticks && seen_ticks < 3UL) {
            seen_ticks = kernel_ticks;
            uart_puts("[R-OS] Kernel execution resumed (tick=");
            uart_put_u64((uint64_t)seen_ticks);
            uart_puts(")\n");
        }
    }

    /* Test D: Run controlled synchronous BRK #0 exception test separately from IRQ test. */
    disable_irq();
    int brk_ok = exception_trigger_test_brk();
    if (brk_ok != 0) {
        uart_puts("[R-OS] Kernel execution resumed\n");
    } else {
        uart_puts("[R-OS] ERROR: Controlled breakpoint recovery check failed\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    uart_puts("[R-OS][KERNEL] Exception and timer subsystems ready\n");

    /* Re-enable IRQ so kernel continues servicing timer interrupts in idle loop. */
    enable_irq();
    while (1) {
        __asm__ volatile("wfi");
    }
}
