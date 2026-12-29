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
#include "day07_tests.h"
#include "day08_tests.h"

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
    if (!kernel_memory_test()) {
        uart_puts("[R-OS][KERNEL] ERROR: Memory tests failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Protected EL0 user address spaces & hardware isolation suite */
    if (!test_process_isolation_suite()) {
        uart_puts("[R-OS][KERNEL] ERROR: User memory isolation suite failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Cooperative kernel-thread lifecycle, ready queue & context-switching suite */
    if (!test_threads_suite()) {
        uart_puts("[R-OS][KERNEL] ERROR: Thread lifecycle suite failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Day 07 deterministic preemptive Round-Robin scheduler (10 ms quantum) */
    if (!test_day07_scheduler_suite()) {
        uart_puts("[R-OS][KERNEL] ERROR: Day 07 scheduler suite failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Day 08 typed IPC endpoints, permissions, deadlines, RPC & 5x1000 benchmark */
    if (!test_day08_ipc_suite()) {
        uart_puts("[R-OS][KERNEL] ERROR: Day 08 IPC suite failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

    /* Day 03 timer regression (1-second heartbeat) & controlled BRK #0 check */
    timer_init();
    enable_irq();
    uart_puts("[R-OS] IRQ enabled\n");

    uart_puts("[R-OS] Kernel execution started\n");

    unsigned long seen_ticks = 0UL;
    while (seen_ticks < 2UL) {
        disable_irq();
        if (kernel_ticks == seen_ticks) {
            /* On ARMv8, a pending masked IRQ still wakes WFI with zero missed-wakeup window. */
            __asm__ volatile("wfi");
        }
        enable_irq();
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

    uart_puts("[R-OS][KERNEL] Microkernel memory, isolation, thread, scheduler, IPC, exception, and timer subsystems ready\n");

    enable_irq();
    while (1) {
        __asm__ volatile("wfi");
    }
}
