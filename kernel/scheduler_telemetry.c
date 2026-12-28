#include <stdint.h>
#include <stdbool.h>
#include "scheduler_telemetry.h"
#include "timer.h"
#include "uart.h"

static sched_global_stats_t g_stats;
static sched_trace_entry_t g_trace[SCHED_TRACE_CAPACITY];
static uint64_t g_epoch_tick = 0ULL;

static const char *event_name(sched_event_t ev)
{
    switch (ev) {
    case SCHED_EV_READY:   return "READY";
    case SCHED_EV_SELECT:  return "SELECT";
    case SCHED_EV_PREEMPT: return "PREEMPT";
    case SCHED_EV_YIELD:   return "YIELD";
    case SCHED_EV_BLOCK:   return "BLOCK";
    case SCHED_EV_WAKE:    return "WAKE";
    case SCHED_EV_EXIT:    return "EXIT";
    case SCHED_EV_IDLE:    return "IDLE";
    default:               return "UNKNOWN";
    }
}

void sched_telemetry_reset(uint64_t start_tick)
{
    g_stats.sched_ticks = 0ULL;
    g_stats.context_switches = 0ULL;
    g_stats.preemptions = 0ULL;
    g_stats.idle_ticks = 0ULL;
    g_stats.max_queue_len = 0U;
    g_stats.trace_count = 0U;
    g_epoch_tick = start_tick;
}

void sched_telemetry_record_tick(uint32_t queue_len, bool is_idle)
{
    g_stats.sched_ticks++;
    if (queue_len > g_stats.max_queue_len) {
        g_stats.max_queue_len = queue_len;
    }
    if (is_idle) {
        g_stats.idle_ticks++;
    }
}

void sched_telemetry_record_event(sched_event_t ev, uint64_t thread_id, uint32_t queue_len, uint64_t now_tick)
{
    if (queue_len > g_stats.max_queue_len) {
        g_stats.max_queue_len = queue_len;
    }
    if (g_stats.trace_count < SCHED_TRACE_CAPACITY) {
        uint64_t rel = (now_tick >= g_epoch_tick) ? (now_tick - g_epoch_tick) : 0ULL;
        sched_trace_entry_t *e = &g_trace[g_stats.trace_count++];
        e->timestamp_us = timer_ticks_to_us(rel);
        e->event = (uint32_t)ev;
        e->thread_id = (uint32_t)thread_id;
        e->queue_len = queue_len;
    }
}

void sched_telemetry_on_enqueue(thread_t *thread, uint64_t now_tick, uint32_t queue_len)
{
    if (thread == (thread_t *)0) {
        return;
    }
    thread->meta.ready_since_tick = now_tick;
    if (thread->meta.first_ready_tick == 0ULL) {
        thread->meta.first_ready_tick = now_tick;
    }
    if (queue_len > g_stats.max_queue_len) {
        g_stats.max_queue_len = queue_len;
    }
}

void sched_telemetry_on_switch(thread_t *prev, thread_t *next, bool is_preempt, uint64_t now_tick, uint32_t queue_len)
{
    if (prev != (thread_t *)0 && prev->meta.run_start_tick != 0ULL && now_tick >= prev->meta.run_start_tick) {
        prev->meta.cpu_runtime_ticks += (now_tick - prev->meta.run_start_tick);
        prev->meta.run_start_tick = 0ULL;
    }

    if (is_preempt) {
        g_stats.preemptions++;
        if (prev != (thread_t *)0) {
            prev->meta.preemptions++;
            sched_telemetry_record_event(SCHED_EV_PREEMPT, prev->id, queue_len, now_tick);
        }
    }

    if (next != (thread_t *)0) {
        if (next->meta.ready_since_tick != 0ULL && now_tick >= next->meta.ready_since_tick) {
            next->meta.waiting_ticks += (now_tick - next->meta.ready_since_tick);
            next->meta.ready_since_tick = 0ULL;
        }
        if (!next->meta.has_first_response && next->meta.first_ready_tick != 0ULL && now_tick >= next->meta.first_ready_tick) {
            next->meta.first_response_ticks = now_tick - next->meta.first_ready_tick;
            next->meta.has_first_response = true;
        }
        next->meta.run_start_tick = now_tick;
        next->meta.context_switches++;
        g_stats.context_switches++;

        if (next->is_idle) {
            sched_telemetry_record_event(SCHED_EV_IDLE, next->id, queue_len, now_tick);
        } else {
            sched_telemetry_record_event(SCHED_EV_SELECT, next->id, queue_len, now_tick);
        }
    }
}

void sched_telemetry_on_exit(thread_t *thread, uint64_t now_tick, uint32_t queue_len)
{
    if (thread == (thread_t *)0) {
        return;
    }
    if (thread->meta.run_start_tick != 0ULL && now_tick >= thread->meta.run_start_tick) {
        thread->meta.cpu_runtime_ticks += (now_tick - thread->meta.run_start_tick);
        thread->meta.run_start_tick = 0ULL;
    }
    if (thread->meta.created_tick != 0ULL && now_tick >= thread->meta.created_tick) {
        thread->meta.completion_ticks = now_tick - thread->meta.created_tick;
    }
    sched_telemetry_record_event(SCHED_EV_EXIT, thread->id, queue_len, now_tick);
}

const sched_global_stats_t *sched_telemetry_stats(void)
{
    return &g_stats;
}

void sched_telemetry_print_trace(uint32_t max_entries)
{
    uint32_t n = (g_stats.trace_count < max_entries) ? g_stats.trace_count : max_entries;
    uart_puts("[R-OS][TRACE] Compact scheduler trace (");
    uart_put_u64((uint64_t)n);
    uart_puts("/");
    uart_put_u64((uint64_t)g_stats.trace_count);
    uart_puts(" entries):\n");
    for (uint32_t i = 0U; i < n; i++) {
        uart_puts("[R-OS][TRACE]   t=");
        uart_put_u64(g_trace[i].timestamp_us);
        uart_puts("us ev=");
        uart_puts(event_name((sched_event_t)g_trace[i].event));
        uart_puts(" tid=");
        uart_put_u64((uint64_t)g_trace[i].thread_id);
        uart_puts(" qlen=");
        uart_put_u64((uint64_t)g_trace[i].queue_len);
        uart_puts("\n");
    }
}