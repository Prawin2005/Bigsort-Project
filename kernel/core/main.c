#include <stdint.h>
#include "uart.h"
#include "exception.h"
#include "fault_report.h"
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
#ifdef ROS_FAULT_INJECT_F04
#include "ipc.h"
#endif

#if defined(ROS_FAULT_INJECT_F01) || defined(ROS_FAULT_INJECT_F02) || \
    defined(ROS_FAULT_INJECT_F03) || defined(ROS_FAULT_INJECT_F04)
static void safe_halt(void)
{
    disable_irq();
    while (1) {
        __asm__ volatile("wfe");
    }
}
#endif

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

#ifdef ROS_FAULT_INJECT_F02
    /* Test-only F-02: deliberate unarmed EL1 brk #0 (must halt via ros_sync_handler). */
    uart_puts("[R-OS][TEST] Injecting F-02 controlled unarmed EL1 breakpoint\n");
    __asm__ volatile("brk #0");
    /* Must never reach here. */
    safe_halt();
#endif

    /* Physical memory map, bitmap allocator, identity-mapped MMU, and allocator tests */
    memory_map_init();
    memory_map_print();
    page_allocator_init();

#ifdef ROS_FAULT_INJECT_F01
    /* Test-only F-01: simulate unavailable required paging init stage (no READY marker). */
    ros_report_fault_event("STARTUP_FAILURE", "PLATFORM_MEMORY", "REQUIRED_INIT_FAILED",
                           "F-01", paging_kernel_l1_table(), 0ULL, "SAFE_HALT",
                           "Required paging initialization unavailable");
    safe_halt();
#endif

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

#ifdef ROS_FAULT_INJECT_F04
    /* Test-only F-04: force ADD IPC service startup failure; verify dependent call fails cleanly. */
    {
        ipc_init();
        ros_ipc_handle_t svc_mgr;
        ros_ipc_handle_t cli_h;
        uint32_t ep_id = 0U;
        ros_ipc_status_t cst = ros_ipc_endpoint_create(IPC_RIGHT_ALL, false, &svc_mgr, &ep_id);
        ros_ipc_status_t dep_st = ROS_IPC_INVALID_STATE;
        if (cst == ROS_IPC_OK) {
            (void)ros_ipc_handle_derive(svc_mgr, 0U, IPC_RIGHT_SEND, &cli_h);
            /* Deliberately do NOT activate service endpoint (stays IPC_EP_CREATED). */
            struct { ros_ipc_header_t hdr; ros_add_request_t body; } req;
            req.hdr.interface_id = ROS_IPC_IFACE_ADD;
            req.hdr.version = ROS_IPC_VERSION_1;
            req.hdr.message_type = ROS_IPC_MSG_ADD_REQ;
            req.hdr.flags = ROS_IPC_FLAG_NONE;
            req.hdr.request_id = 7001U;
            req.hdr.payload_length = (uint32_t)sizeof(ros_add_request_t);
            req.body.value_a = 1U;
            req.body.value_b = 2U;
            dep_st = ros_ipc_send(cli_h, &req, sizeof(req), ROS_IPC_NONBLOCKING);
        }
        uart_puts("[R-OS][TEST] F-04 dependent request status: ");
        uart_puts(ros_ipc_status_name(dep_st));
        uart_puts("\n");
        ros_report_fault_event("SERVICE_STARTUP_FAILURE", "IPC_SERVICE", "SERVICE_INIT_FAILED",
                               "F-04", (uint64_t)ep_id, (uint64_t)dep_st, "SERVICE_STOPPED_SAFE_HALT",
                               "ADD service failed startup; dependent request rejected");
        safe_halt();
    }
#endif

    /* Day 08 typed IPC endpoints, permissions, deadlines, RPC & 5x1000 benchmark */
    if (!test_day08_ipc_suite()) {
        uart_puts("[R-OS][KERNEL] ERROR: Day 08 IPC suite failed; halting.\n");
        while (1) {
            __asm__ volatile("wfe");
        }
    }

#ifdef ROS_FAULT_INJECT_F03
    /* Test-only F-03: suppress timer interrupt and run bounded 200 ms deadline wait. */
    {
        kernel_ticks = 0UL;
        timer_init();
        /* Mask virtual timer interrupt output (ENABLE=1, IMASK=1 -> no IRQ delivered). */
        __asm__ volatile("msr CNTV_CTL_EL0, %0" :: "r"(3UL));
        __asm__ volatile("isb");
        enable_irq();

        uint64_t freq = (uint64_t)timer_frequency();
        uint64_t deadline = timer_read_counter() + ((freq * 200ULL) / 1000ULL);
        while (timer_read_counter() < deadline && kernel_ticks == 0UL) {
            /* Bounded poll until deadline expires */
        }
        disable_irq();
        if (kernel_ticks == 0UL) {
            ros_report_fault_event("TIMER_TIMEOUT", "TIMER", "MISSING_TICK",
                                   "F-03", 0ULL, (uint64_t)kernel_ticks, "SAFE_HALT",
                                   "Timer not observed within deadline");
        }
        safe_halt();
    }
#endif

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
