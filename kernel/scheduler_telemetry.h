#ifndef SCHEDULER_TELEMETRY_H
#define SCHEDULER_TELEMETRY_H

#include <stdint.h>
#include "thread.h"

#define SCHED_TRACE_CAPACITY 128U

typedef enum {
    SCHED_EV_READY = 0,
    SCHED_EV_SELECT,
    SCHED_EV_PREEMPT,
    SCHED_EV_YIELD,
    SCHED_EV_BLOCK,
    SCHED_EV_WAKE,
    SCHED_EV_EXIT,
    SCHED_EV_IDLE
} sched_event_t;

typedef struct {
    uint64_t timestamp_us;
    uint32_t event;
    uint32_t thread_id;
    uint32_t queue_len;
} sched_trace_entry_t;

typedef struct {
    uint64_t sched_ticks;
    uint64_t context_switches;
    uint64_t preemptions;
    uint64_t idle_ticks;
    uint32_t max_queue_len;
    uint32_t trace_count;
} sched_global_stats_t;

void sched_telemetry_reset(uint64_t start_tick);
void sched_telemetry_record_tick(uint32_t queue_len, bool is_idle);
void sched_telemetry_record_event(sched_event_t ev, uint64_t thread_id, uint32_t queue_len, uint64_t now_tick);
void sched_telemetry_on_enqueue(thread_t *thread, uint64_t now_tick, uint32_t queue_len);
void sched_telemetry_on_switch(thread_t *prev, thread_t *next, bool is_preempt, uint64_t now_tick, uint32_t queue_len);
void sched_telemetry_on_exit(thread_t *thread, uint64_t now_tick, uint32_t queue_len);
const sched_global_stats_t *sched_telemetry_stats(void);
void sched_telemetry_print_trace(uint32_t max_entries);

#endif