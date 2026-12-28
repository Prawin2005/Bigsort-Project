#include <stdint.h>
#include <stdbool.h>
#include "day07_tests.h"
#include "thread.h"
#include "scheduler.h"
#include "scheduler_telemetry.h"
#include "timer.h"
#include "page_allocator.h"
#include "uart.h"

extern uint64_t preempt_sentinel_spin(uint64_t seed, uint64_t iters);

static volatile uint64_t g_preempt_mismatches = 0ULL;
static volatile uint32_t g_p1_done = 0U;
static volatile uint32_t g_p2_done = 0U;
static volatile uint64_t g_spin_iters = 0ULL;

static void preempt_cpu_1(void)
{
    /* ZERO voluntary yields: relies strictly on 10 ms timer preemption. */
    g_preempt_mismatches += preempt_sentinel_spin(0x1357000000000000ULL, g_spin_iters);
    g_p1_done = 1U;
    thread_exit();
}

static void preempt_cpu_2(void)
{
    /* ZERO voluntary yields: verifies register/NZCV/PC preservation across IRQs. */
    g_preempt_mismatches += preempt_sentinel_spin(0x2468000000000000ULL, g_spin_iters);
    g_p2_done = 1U;
    thread_exit();
}

int day07_preemption_test(uint64_t iters_per_ms)
{
    uint64_t free_before = page_free_count();
    g_preempt_mismatches = 0ULL;
    g_p1_done = 0U;
    g_p2_done = 0U;
    /* ~35 ms pure CPU loop per thread -> multiple 10 ms preemptions each. */
    g_spin_iters = iters_per_ms * 35ULL;

    scheduler_init_quiet(1);
    thread_t *p1 = thread_create_workload("P1", preempt_cpu_1, WORKLOAD_CPU_BOUND, 1U);
    thread_t *p2 = thread_create_workload("P2", preempt_cpu_2, WORKLOAD_CPU_BOUND, 1U);
    if (p1 == (thread_t *)0 || p2 == (thread_t *)0) {
        uart_puts("[R-OS][D07][TEST] FAIL: Preemption thread create failed\n");
        return 0;
    }

    scheduler_start_preemptive();

    const sched_global_stats_t *st = sched_telemetry_stats();
    int pass = (g_p1_done == 1U) &&
               (g_p2_done == 1U) &&
               (g_preempt_mismatches == 0ULL) &&
               (st->preemptions >= 2ULL) &&
               (page_free_count() == free_before);

    uart_puts("[R-OS][D07][PREEMPT] preemptions=");
    uart_put_u64(st->preemptions);
    uart_puts(" switches=");
    uart_put_u64(st->context_switches);
    uart_puts(" reg_mismatches=");
    uart_put_u64(g_preempt_mismatches);
    uart_puts(" free=");
    uart_put_u64(page_free_count());
    uart_puts("\n");

    if (pass) {
        uart_puts("[R-OS][D07][TEST] Timer preemption & full register preservation: PASS\n");
    } else {
        uart_puts("[R-OS][D07][TEST] Timer preemption & full register preservation: FAIL\n");
    }
    return pass;
}