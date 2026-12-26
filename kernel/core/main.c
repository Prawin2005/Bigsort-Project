#include <stdint.h>
#include "uart.h"
#include "exception.h"
#include "gic.h"
#include "timer.h"
#include "interrupt.h"
#include "memory_map.h"
#include "page_allocator.h"
#include "paging.h"
#include "memory_test.h"
#include "day05_tests.h"
#include "day06_tests.h"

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
        uart_puts("[R-OS][KERNEL] ERROR: Expected EL1; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Exception vectors (VBAR_EL1) */
    exception_init();

    /* Physical memory map, bitmap allocator, identity-mapped MMU, and allocator tests */
    memory_map_init();
    memory_map_print();
    page_allocator_init();
    paging_init();
    kernel_memory_test();

    /* Protected EL0 user address spaces & hardware isolation suite */
    test_process_isolation_suite();

    /* Cooperative kernel-thread lifecycle, ready queue & context-switching suite */
    test_threads_suite();

    /* Interrupt controller & ARM Generic Virtual Timer */
    gic_init();
    timer_init();
    enable_irq();
    uart_puts("[R-OS] IRQ enabled\n");

    uart_puts("[R-OS] Kernel execution started\n");

    unsigned long seen_ticks = 0UL;
    while (seen_ticks < 2UL) {
        if (kernel_ticks == seen_ticks) {
            __asm__ volatile("wfi");
        }
        while (seen_ticks < kernel_ticks && seen_ticks < 2UL) {
            seen_ticks = kernel_ticks;
            uart_puts("[R-OS] Kernel execution resumed (tick=");
            uart_put_u64((uint64_t)seen_ticks);
            uart_puts(")\n");
        }
    }

    /* Controlled EL1 synchronous BRK #0 regression check */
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

    uart_puts("[R-OS][KERNEL] Microkernel memory, isolation, thread, exception, and timer subsystems ready\n");

    enable_irq();
    while (1) {
        __asm__ volatile("wfi");
    }
}
