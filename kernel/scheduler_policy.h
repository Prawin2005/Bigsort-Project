#ifndef SCHEDULER_POLICY_H
#define SCHEDULER_POLICY_H

#include <stdint.h>
#include <stdbool.h>
#include "thread.h"

#define SCHED_DEFAULT_QUANTUM_MS 10U
#define SCHED_MIN_QUANTUM_MS     1U
#define SCHED_MAX_QUANTUM_MS     100U
#define SCHED_MAX_PRIORITY       31U

typedef enum {
    SCHED_POLICY_RR_BASELINE = 0
} sched_policy_id_t;

typedef struct {
    uint64_t thread_id;
    uint32_t suggested_priority;
    uint32_t suggested_quantum_ms;
    uint64_t expires_at_tick;
    bool source_authorized;
    bool realtime_protected;
} sched_hint_t;

typedef enum {
    HINT_OK = 0,
    HINT_ERR_NULL,
    HINT_ERR_UNAUTHORIZED,
    HINT_ERR_REALTIME_PROTECTED,
    HINT_ERR_INVALID_THREAD,
    HINT_ERR_INVALID_STATE,
    HINT_ERR_INVALID_PRIORITY,
    HINT_ERR_INVALID_QUANTUM,
    HINT_ERR_EXPIRED,
    HINT_ERR_POLICY_FIXED
} sched_hint_status_t;

void scheduler_policy_init(void);
sched_policy_id_t scheduler_policy_active(void);
uint32_t scheduler_policy_quantum_ms(void);
thread_t *scheduler_policy_pick_next(void);
sched_hint_status_t scheduler_policy_validate_hint(const sched_hint_t *hint, uint64_t now_tick);

#endif