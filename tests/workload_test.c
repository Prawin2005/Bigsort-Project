#include <stdint.h>
#include <stdbool.h>
#include "day07_tests.h"
#include "thread.h"
#include "scheduler.h"
#include "scheduler_policy.h"
#include "scheduler_telemetry.h"
#include "timer.h"
#include "interrupt.h"
#include "gic.h"
#include "page_allocator.h"
#include "uart.h"

extern uint64_t preempt_sentinel_spin(uint64_t seed, uint64_t iters);

typedef struct {
    uint64_t thread_id;
    workload_type_t workload;
    uint64_t first_response_us;
    uint64_t cpu_runtime_us;
    uint64_t waiting_time_us;
    uint64_t preemptions;
    uint64_t context_switches;
    int passed;
} wl_result_t;

static volatile uint64_t g_iters_t1 = 0ULL;
static volatile uint64_t g_iters_t2 = 0ULL;
static volatile uint64_t g_iters_t3 = 0ULL;
static volatile uint64_t g_wl_mismatches = 0ULL;
static volatile uint32_t g_wl_done_mask = 0U;
static volatile uint32_t g_idle_seen = 0U;
static wl_result_t g_cur_res[3];

static void snapshot_and_mark_done(uint32_t slot, uint32_t bit)
{
    thread_t *cur = scheduler_current();
    uint64_t now = timer_read_counter();
    uint64_t rt_ticks = cur->meta.cpu_runtime_ticks;
    if (cur->meta.run_start_tick != 0ULL && now >= cur->meta.run_start_tick) {
        rt_ticks += (now - cur->meta.run_start_tick);
    }

    g_cur_res[slot].thread_id = cur->id;
    g_cur_res[slot].workload = cur->meta.workload_type;
    g_cur_res[slot].first_response_us = timer_ticks_to_us(cur->meta.first_response_ticks);
    g_cur_res[slot].cpu_runtime_us = timer_ticks_to_us(rt_ticks);
    g_cur_res[slot].waiting_time_us = timer_ticks_to_us(cur->meta.waiting_ticks);
    g_cur_res[slot].preemptions = cur->meta.preemptions;
    g_cur_res[slot].context_switches = cur->meta.context_switches;
    g_cur_res[slot].passed = 1;
    g_wl_done_mask |= bit;
}

static void t1_interactive_entry(void)
{
    /* Short responsive workload (2 short bursts separated by a 10 ms timed sleep). */
    g_wl_mismatches += preempt_sentinel_spin(0xA100000000000000ULL, g_iters_t1);
    thread_sleep_ticks((uint64_t)timer_interval_ticks());
    g_wl_mismatches += preempt_sentinel_spin(0xA200000000000000ULL, g_iters_t1);
    snapshot_and_mark_done(0U, 1U);
    thread_exit();
}

static void t2_cpu_bound_entry(void)
{
    /* Continuous CPU-bound computation with ZERO voluntary yields. */
    g_wl_mismatches += preempt_sentinel_spin(0xB100000000000000ULL, g_iters_t2);
    snapshot_and_mark_done(1U, 2U);
    thread_exit();
}

static void t3_background_entry(void)
{
    /* Repeatable batch computation (no voluntary yield). */
    g_wl_mismatches += preempt_sentinel_spin(0xC100000000000000ULL, g_iters_t3);
    snapshot_and_mark_done(2U, 4U);
    thread_exit();
}

static void idle_probe_entry(void)
{
    /* Exercises dedicated idle path once all normal threads briefly sleep/block. */
    thread_sleep_ticks((uint64_t)timer_interval_ticks() * 2ULL);
    g_idle_seen = 1U;
    thread_exit();
}

static int verify_idle_thread_runs(void)
{
    uint64_t free_before = page_free_count();
    g_idle_seen = 0U;

    scheduler_init_quiet(1);
    thread_t *sleeper = thread_create_workload("SLP", idle_probe_entry, WORKLOAD_IO_BOUND, 1U);
    if (sleeper == (thread_t *)0) {
        return 0;
    }

    scheduler_start_preemptive();

    const sched_global_stats_t *st = sched_telemetry_stats();
    int pass = (g_idle_seen == 1U) && (st->idle_ticks >= 1ULL) && (page_free_count() == free_before);
    uart_puts("[R-OS][D07][IDLE] idle_ticks=");
    uart_put_u64(st->idle_ticks);
    uart_puts(" free=");
    uart_put_u64(page_free_count());
    uart_puts("\n");
    if (pass) {
        uart_puts("[R-OS][D07][TEST] Dedicated idle thread & timed wake: PASS\n");
    } else {
        uart_puts("[R-OS][D07][TEST] Dedicated idle thread & timed wake: FAIL\n");
    }
    return pass;
}

static uint64_t calibrate_iters_per_ms(void)
{
    const uint64_t probe_iters = 500000ULL;
    uint64_t t0 = timer_read_counter();
    (void)preempt_sentinel_spin(0x5555000000000000ULL, probe_iters);
    uint64_t t1 = timer_read_counter();
    uint64_t us = timer_ticks_to_us(t1 - t0);
    if (us == 0ULL) {
        us = 1ULL;
    }
    uint64_t per_ms = (probe_iters * 1000ULL) / us;
    if (per_ms < 10000ULL) {
        per_ms = 10000ULL;
    }
    return per_ms;
}

static void print_csv_row(uint32_t run_id, const wl_result_t *r)
{
    uart_put_u64((uint64_t)run_id);
    uart_puts(",");
    uart_put_u64(r->thread_id);
    uart_puts(",");
    uart_puts(workload_type_name(r->workload));
    uart_puts(",");
    uart_put_u64(r->first_response_us);
    uart_puts(",");
    uart_put_u64(r->cpu_runtime_us);
    uart_puts(",");
    uart_put_u64(r->waiting_time_us);
    uart_puts(",");
    uart_put_u64(r->preemptions);
    uart_puts(",");
    uart_put_u64(r->context_switches);
    uart_puts(",");
    uart_puts(r->passed ? "PASS\n" : "FAIL\n");
}

int day07_workload_benchmark(uint64_t iters_per_ms)
{
    int all_pass = 1;
    uint64_t free_before = page_free_count();

    /* T1: ~24 ms (2 x 12 ms bursts + 10 ms sleep), T2: ~55 ms CPU-bound, T3: ~45 ms batch */
    g_iters_t1 = iters_per_ms * 12ULL;
    g_iters_t2 = iters_per_ms * 55ULL;
    g_iters_t3 = iters_per_ms * 45ULL;

    uart_puts("[R-OS][D07] Starting 5 repeatable Round-Robin benchmark runs (quantum=10 ms)\n");
    uart_puts("---DAY07_CSV_BEGIN---\n");
    uart_puts("run_id,thread_id,workload_type,first_response_us,cpu_runtime_us,waiting_time_us,preemptions,context_switches,status\n");

    for (uint32_t run = 1U; run <= 5U; run++) {
        g_wl_mismatches = 0ULL;
        g_wl_done_mask = 0U;
        for (uint32_t s = 0U; s < 3U; s++) {
            g_cur_res[s].passed = 0;
        }

        scheduler_init_quiet(1);
        thread_t *t1 = thread_create_workload("T1", t1_interactive_entry, WORKLOAD_INTERACTIVE, 1U);
        thread_t *t2 = thread_create_workload("T2", t2_cpu_bound_entry,   WORKLOAD_CPU_BOUND,   1U);
        thread_t *t3 = thread_create_workload("T3", t3_background_entry,  WORKLOAD_BACKGROUND,  1U);
        if (t1 == (thread_t *)0 || t2 == (thread_t *)0 || t3 == (thread_t *)0) {
            all_pass = 0;
            uart_puts("[R-OS][D07][TEST] FAIL: Benchmark thread creation failed\n");
            break;
        }

        scheduler_start_preemptive();

        int run_ok = (g_wl_done_mask == 7U) &&
                     (g_wl_mismatches == 0ULL) &&
                     (g_cur_res[1].preemptions >= 1ULL) &&
                     (page_free_count() == free_before);
        if (!run_ok) {
            all_pass = 0;
            for (uint32_t s = 0U; s < 3U; s++) {
                g_cur_res[s].passed = 0;
            }
        }

        for (uint32_t s = 0U; s < 3U; s++) {
            print_csv_row(run, &g_cur_res[s]);
        }
    }

    uart_puts("---DAY07_CSV_END---\n");
    sched_telemetry_print_trace(24U);

    if (all_pass) {
        uart_puts("[R-OS][D07][TEST] 5-run workload benchmark & T2 preemption: PASS\n");
    } else {
        uart_puts("[R-OS][D07][TEST] 5-run workload benchmark & T2 preemption: FAIL\n");
    }
    return all_pass;
}

int test_day07_scheduler_suite(void)
{
    uint64_t free_before = page_free_count();
    int pass = 1;

    uart_puts("[R-OS][D07] Deterministic preemptive CPU scheduler suite started\n");

    /* 1. Unit tests (queue, remove, empty, idle guard, hint validation gate). */
    if (!day07_scheduler_unit_tests()) {
        pass = 0;
    }

    /* 2. Bring up GICv2 + Virtual Timer at 10 ms quantum (quiet mode during benchmarks). */
    gic_init();
    timer_quiet_mode(1);
    timer_init();
    timer_set_quantum_ms(SCHED_DEFAULT_QUANTUM_MS);
    uart_puts("[R-OS][D07] Timer quantum configured: ");
    uart_put_u64((uint64_t)timer_interval_ticks());
    uart_puts(" ticks (10 ms @ ");
    uart_put_u64((uint64_t)timer_frequency());
    uart_puts(" Hz)\n");

    uint64_t iters_per_ms = calibrate_iters_per_ms();
    uart_puts("[R-OS][D07] Calibrated CPU spin loop: ");
    uart_put_u64(iters_per_ms);
    uart_puts(" iters/ms\n");

    /* 3. Dedicated idle thread & timed wakeup test. */
    if (!verify_idle_thread_runs()) {
        pass = 0;
    }

    /* 4. Preemption & register/NZCV preservation test (no voluntary yields). */
    if (!day07_preemption_test(iters_per_ms)) {
        pass = 0;
    }

    /* 5. Five repeatable Round-Robin benchmark runs (T1, T2, T3). */
    if (!day07_workload_benchmark(iters_per_ms)) {
        pass = 0;
    }

    /* Restore quiet=0, preempt=0, 1-second timer interval, and zero tick count for Day 03 regression. */
    disable_irq();
    scheduler_set_preempt_mode(0);
    scheduler_set_quiet(0);
    timer_quiet_mode(0);
    timer_set_interval_ticks(timer_frequency());
    kernel_ticks = 0UL;

    if (page_free_count() != free_before) {
        pass = 0;
        uart_puts("[R-OS][D07][TEST] FAIL: Day 07 suite leaked physical pages\n");
    }

    if (pass) {
        uart_puts("[R-OS][D07] Deterministic CPU scheduler verified (free=");
        uart_put_u64(page_free_count());
        uart_puts(")\n");
    } else {
        uart_puts("[R-OS][D07] Deterministic CPU scheduler FAILED\n");
    }

    return pass;
}