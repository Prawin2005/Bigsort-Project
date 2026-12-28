#include <stdint.h>
#include <stdbool.h>
#include "day07_tests.h"
#include "thread.h"
#include "thread_queue.h"
#include "scheduler.h"
#include "scheduler_policy.h"
#include "page_allocator.h"
#include "timer.h"
#include "uart.h"

static void dummy_entry(void)
{
    thread_exit();
}

int day07_scheduler_unit_tests(void)
{
    int pass = 1;
    uint64_t free_before = page_free_count();

    scheduler_init_quiet(1);

    /* 1. Idle thread exists and is never accepted into normal ready queue. */
    thread_t *idle = scheduler_idle_thread();
    if (idle == (thread_t *)0 || !idle->is_idle || scheduler_enqueue(idle)) {
        pass = 0;
        uart_puts("[R-OS][D07][TEST] FAIL: Idle thread validation failed\n");
    }

    /* 2. FIFO enqueue, duplicate rejection, middle/head/tail remove, empty check. */
    thread_t *t1 = thread_create_workload("U1", dummy_entry, WORKLOAD_INTERACTIVE, 1U);
    thread_t *t2 = thread_create_workload("U2", dummy_entry, WORKLOAD_CPU_BOUND, 1U);
    thread_t *t3 = thread_create_workload("U3", dummy_entry, WORKLOAD_BACKGROUND, 1U);
    if (t1 == (thread_t *)0 || t2 == (thread_t *)0 || t3 == (thread_t *)0) {
        uart_puts("[R-OS][D07][TEST] FAIL: Failed creating unit-test threads\n");
        return 0;
    }

    if (scheduler_queue_empty() || thread_queue_count() != 3U) {
        pass = 0;
    }
    if (scheduler_enqueue(t1) || scheduler_enqueue(t2)) {
        pass = 0;
    }
    if (!scheduler_remove(t2) || thread_queue_contains(t2) || thread_queue_count() != 2U) {
        pass = 0;
    }
    if (scheduler_remove(t2)) {
        pass = 0;
    }

    thread_t *d1 = scheduler_dequeue();
    thread_t *d2 = scheduler_dequeue();
    if (d1 != t1 || d2 != t3 || !scheduler_queue_empty()) {
        pass = 0;
    }

    /* 3. Hint validation gate rejects invalid, unauthorized, expired, and baseline-locked hints. */
    uint64_t now = timer_read_counter();
    sched_hint_t bad_auth = { t1->id, 2U, 10U, now + 1000ULL, false, false };
    sched_hint_t bad_rt   = { t1->id, 2U, 10U, now + 1000ULL, true,  true  };
    sched_hint_t bad_exp  = { t1->id, 2U, 10U, now,           true,  false };
    sched_hint_t bad_prio = { t1->id, 99U, 10U, now + 1000ULL, true, false };
    sched_hint_t bad_q    = { t1->id, 2U, 500U, now + 1000ULL, true, false };
    sched_hint_t valid_h  = { t1->id, 2U, 10U, now + 1000ULL, true,  false };

    if (scheduler_policy_validate_hint((const sched_hint_t *)0, now) != HINT_ERR_NULL ||
        scheduler_policy_validate_hint(&bad_auth, now) != HINT_ERR_UNAUTHORIZED ||
        scheduler_policy_validate_hint(&bad_rt,   now) != HINT_ERR_REALTIME_PROTECTED ||
        scheduler_policy_validate_hint(&bad_exp,  now) != HINT_ERR_EXPIRED ||
        scheduler_policy_validate_hint(&bad_prio, now) != HINT_ERR_INVALID_PRIORITY ||
        scheduler_policy_validate_hint(&bad_q,    now) != HINT_ERR_INVALID_QUANTUM ||
        scheduler_policy_validate_hint(&valid_h,  now) != HINT_ERR_POLICY_FIXED) {
        pass = 0;
        uart_puts("[R-OS][D07][TEST] FAIL: Scheduling hint validation mismatch\n");
    }

    /* Clean up unit-test TCBs and idle thread. */
    thread_destroy_reaped(t1);
    thread_destroy_reaped(t2);
    thread_destroy_reaped(t3);
    thread_destroy_reaped(idle);
    scheduler_init_quiet(1);
    thread_destroy_reaped(scheduler_idle_thread());

    if (page_free_count() != free_before) {
        pass = 0;
        uart_puts("[R-OS][D07][TEST] FAIL: Unit test leaked pages\n");
    }

    if (pass) {
        uart_puts("[R-OS][D07][TEST] Scheduler init, FIFO queue, remove, idle & hint gate: PASS\n");
    }
    return pass;
}