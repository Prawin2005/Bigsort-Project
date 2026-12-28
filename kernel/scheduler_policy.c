#include <stdint.h>
#include <stdbool.h>
#include "scheduler_policy.h"
#include "thread_queue.h"

static sched_policy_id_t g_active_policy = SCHED_POLICY_RR_BASELINE;
static uint32_t g_quantum_ms = SCHED_DEFAULT_QUANTUM_MS;

void scheduler_policy_init(void)
{
    g_active_policy = SCHED_POLICY_RR_BASELINE;
    g_quantum_ms = SCHED_DEFAULT_QUANTUM_MS;
}

sched_policy_id_t scheduler_policy_active(void)
{
    return g_active_policy;
}

uint32_t scheduler_policy_quantum_ms(void)
{
    return g_quantum_ms;
}

/* Deterministic single-core Round-Robin baseline: always select FIFO head. */
thread_t *scheduler_policy_pick_next(void)
{
    return scheduler_dequeue();
}

/*
 * Microkernel validation gate for future Kernel Intelligence Layer hints.
 * Day 07 keeps the fixed Round-Robin baseline active: even structurally valid
 * hints are rejected with HINT_ERR_POLICY_FIXED so adaptive overrides cannot
 * activate until later milestones authorize them.
 */
sched_hint_status_t scheduler_policy_validate_hint(const sched_hint_t *hint, uint64_t now_tick)
{
    if (hint == (const sched_hint_t *)0) {
        return HINT_ERR_NULL;
    }
    if (!hint->source_authorized) {
        return HINT_ERR_UNAUTHORIZED;
    }
    if (hint->realtime_protected) {
        return HINT_ERR_REALTIME_PROTECTED;
    }
    if (hint->expires_at_tick <= now_tick) {
        return HINT_ERR_EXPIRED;
    }
    if (hint->suggested_priority > SCHED_MAX_PRIORITY) {
        return HINT_ERR_INVALID_PRIORITY;
    }
    if (hint->suggested_quantum_ms < SCHED_MIN_QUANTUM_MS ||
        hint->suggested_quantum_ms > SCHED_MAX_QUANTUM_MS) {
        return HINT_ERR_INVALID_QUANTUM;
    }

    thread_t *target = thread_get_by_id(hint->thread_id);
    if (target == (thread_t *)0 || !target->in_use || target->is_bootstrap || target->is_idle) {
        return HINT_ERR_INVALID_THREAD;
    }
    if (target->state == THREAD_TERMINATED || target->state == THREAD_NEW) {
        return HINT_ERR_INVALID_STATE;
    }

    return HINT_ERR_POLICY_FIXED;
}