#include <stdint.h>
#include <stdbool.h>
#include "scheduler.h"
#include "scheduler_policy.h"
#include "scheduler_telemetry.h"
#include "thread_context.h"
#include "ipc.h"
#include "interrupt.h"
#include "timer.h"
#include "uart.h"

extern void coop_to_irq_switch(uint64_t *old_sp, const struct trap_frame *next_tf);

static thread_t *g_current = (thread_t *)0;
static thread_t *g_bootstrap = (thread_t *)0;
static thread_t *g_idle = (thread_t *)0;
static thread_t *g_last_out = (thread_t *)0;
static uint64_t g_switch_count = 0ULL;
static int g_preempt_mode = 0;
static int g_rearm_on_voluntary = 1;
static int g_quiet = 0;

static void idle_thread_entry(void)
{
    while (1) {
        uint64_t flags = irq_save_disable();
        if (!thread_has_active_non_special() && scheduler_queue_empty()) {
            /* All workloads completed; yield back to bootstrap. */
            scheduler_schedule();
        }
        /* Wait for next timer interrupt (pending masked IRQ wakes WFI). */
        __asm__ volatile("wfi");
        irq_restore(flags);
    }
}

static void init_internal(int quiet, int with_idle)
{
    g_quiet = quiet;
    g_preempt_mode = 0;
    thread_queue_init();
    scheduler_policy_init();
    sched_telemetry_reset(timer_read_counter());

    if (g_idle != (thread_t *)0) {
        thread_destroy_reaped(g_idle);
        g_idle = (thread_t *)0;
    }
    if (g_bootstrap == (thread_t *)0) {
        g_bootstrap = thread_alloc_bootstrap();
    } else {
        g_bootstrap->state = THREAD_RUNNING;
        g_bootstrap->has_irq_frame = false;
        g_bootstrap->next = (thread_t *)0;
        g_bootstrap->in_ready_queue = false;
    }
    g_current = (thread_t *)0;
    g_idle = with_idle ? thread_alloc_idle(idle_thread_entry) : (thread_t *)0;
    g_last_out = (thread_t *)0;
    g_switch_count = 0ULL;

    if (!quiet) {
        uart_puts("[R-OS][SCHED] Scheduler initialized\n");
    }
}

void scheduler_init(void)
{
    init_internal(0, 0);
}

void scheduler_init_quiet(int quiet)
{
    init_internal(quiet, 1);
}

void scheduler_set_preempt_mode(int enabled)
{
    uint64_t flags = irq_save_disable();
    g_preempt_mode = enabled;
    irq_restore(flags);
}

void scheduler_set_rearm_on_voluntary(int enabled)
{
    uint64_t flags = irq_save_disable();
    g_rearm_on_voluntary = enabled;
    irq_restore(flags);
}

int scheduler_preempt_active(void)
{
    return g_preempt_mode;
}

int scheduler_is_quiet(void)
{
    return g_quiet;
}

void scheduler_set_quiet(int quiet)
{
    g_quiet = quiet;
}

thread_t *scheduler_current(void)
{
    return g_current;
}

thread_t *scheduler_idle_thread(void)
{
    return g_idle;
}

void scheduler_set_current(thread_t *thread)
{
    g_current = thread;
}

uint64_t scheduler_switch_count(void)
{
    return g_switch_count;
}

void scheduler_finish_switch(void)
{
    if (g_last_out != (thread_t *)0 && !g_last_out->reap_pending &&
        !g_last_out->has_irq_frame && g_last_out->in_use) {
        thread_context_snapshot(g_last_out);
    }
    g_last_out = (thread_t *)0;
    scheduler_reap_terminated();
}

static void copy_trap_frame(struct trap_frame *dst, const struct trap_frame *src)
{
    for (uint32_t i = 0U; i < 31U; i++) {
        dst->x[i] = src->x[i];
    }
    dst->elr = src->elr;
    dst->spsr = src->spsr;
    dst->orig_sp = src->orig_sp;
}

/*
 * Build an EL1h trap_frame matching a cooperative 96-byte context frame.
 * Sets SPSR_EL1 = 0x3C5 (EL1h, DAIF masked) so returning threads execute
 * scheduler_finish_switch() atomically (or thread_bootstrap_enter() enables
 * IRQs right before calling cur->entry() in preemptive mode).
 */
static void unpack_coop_to_trap_frame(const thread_t *t, struct trap_frame *tf)
{
    const uint64_t *frame = (const uint64_t *)(uintptr_t)t->stack_pointer;
    for (uint32_t i = 0U; i < 19U; i++) {
        tf->x[i] = 0ULL;
    }
    for (uint32_t i = 0U; i < 10U; i++) {
        tf->x[19U + i] = frame[i]; /* x19..x28 */
    }
    tf->x[29] = frame[10];
    tf->x[30] = frame[11];
    tf->elr = frame[11];
    tf->spsr = 0x3C5ULL; /* EL1h, D/A/I/F masked */
    tf->orig_sp = t->stack_pointer + 96ULL;
}

void scheduler_start(void)
{
    if (g_bootstrap == (thread_t *)0) {
        return;
    }

    g_current = g_bootstrap;
    g_bootstrap->state = THREAD_RUNNING;

    if (scheduler_queue_empty()) {
        return;
    }

    scheduler_schedule();
    scheduler_finish_switch();
}

void scheduler_start_preemptive(void)
{
    if (g_bootstrap == (thread_t *)0) {
        return;
    }

    uint64_t flags = irq_save_disable();
    g_current = g_bootstrap;
    g_bootstrap->state = THREAD_RUNNING;
    g_preempt_mode = 1;

    if (scheduler_queue_empty() && !thread_has_blocked_threads()) {
        g_preempt_mode = 0;
        irq_restore(flags);
        return;
    }

    /* Reset timer countdown so the first thread always gets a full 10 ms quantum. */
    timer_rearm();
    scheduler_schedule();

    /* Returned here after all workloads finished & idle yielded back. */
    scheduler_finish_switch();
    g_preempt_mode = 0;
    if (g_idle != (thread_t *)0) {
        thread_destroy_reaped(g_idle);
        g_idle = (thread_t *)0;
    }
    irq_restore(flags);
}

void scheduler_schedule(void)
{
    uint64_t flags = irq_save_disable();
    thread_t *prev = g_current;
    thread_t *next = scheduler_policy_pick_next();

    if (next == (thread_t *)0) {
        if (prev != (thread_t *)0 && !prev->is_bootstrap && !prev->is_idle &&
            prev->state == THREAD_RUNNING) {
            irq_restore(flags);
            return;
        }
        if (g_preempt_mode && g_idle != (thread_t *)0 && thread_has_blocked_threads()) {
            next = g_idle;
        } else {
            next = g_bootstrap;
        }
        if (next == (thread_t *)0 || next == prev) {
            irq_restore(flags);
            return;
        }
    }

    if (next == prev) {
        prev->state = THREAD_RUNNING;
        irq_restore(flags);
        return;
    }

    if (!g_quiet) {
        if (prev != (thread_t *)0 && !prev->is_bootstrap && !prev->is_idle && !prev->reap_pending) {
            uart_puts("[R-OS][CTX] Saving ");
            uart_puts(prev->name);
            uart_puts(" context\n");
        }
        if (!next->is_bootstrap && !next->is_idle) {
            uart_puts("[R-OS][CTX] Restoring ");
            uart_puts(next->name);
            uart_puts(" context\n");
            uart_puts("[R-OS][SCHED] ");
            uart_puts(next->name);
            uart_puts(": READY -> RUNNING\n");
        } else if (next->is_bootstrap) {
            uart_puts("[R-OS][SCHED] Ready queue empty; returning to kernel bootstrap\n");
        }
    }

    if (prev != (thread_t *)0 && prev->is_idle && prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
    }
    if (prev != (thread_t *)0) {
        prev->has_irq_frame = false;
    }

    uint64_t now = timer_read_counter();
    sched_telemetry_on_switch(prev, next, false, now, thread_queue_count());

    next->state = THREAD_RUNNING;
    g_current = next;
    g_last_out = prev;
    g_switch_count++;

    uint64_t *old_sp = (prev != (thread_t *)0) ? &prev->stack_pointer : (uint64_t *)0;

    /* Give the newly selected thread a full 10 ms quantum when enabled (Day 07 baseline). */
    if (g_preempt_mode && g_rearm_on_voluntary) {
        timer_rearm();
    }

    if (next->has_irq_frame) {
        next->has_irq_frame = false;
        coop_to_irq_switch(old_sp, &next->irq_frame);
    } else {
        context_switch(old_sp, next->stack_pointer);
    }

    disable_irq();
    scheduler_finish_switch();
    irq_restore(flags);
}

void scheduler_irq_tick(struct trap_frame *tf)
{
    if (!g_preempt_mode || tf == (struct trap_frame *)0) {
        return;
    }

    uint64_t now = timer_read_counter();
    thread_check_timed_wakeups(now);
    ipc_check_timeouts(now);

    thread_t *prev = g_current;
    uint32_t qlen = thread_queue_count();
    sched_telemetry_record_tick(qlen, (prev != (thread_t *)0 && prev->is_idle));

    if (prev == (thread_t *)0 || prev->is_bootstrap) {
        return;
    }

    /* Check if idle can return to bootstrap once all workloads finished. */
    if (prev->is_idle && !thread_has_active_non_special() && scheduler_queue_empty()) {
        if (g_bootstrap != (thread_t *)0) {
            copy_trap_frame(&prev->irq_frame, tf);
            prev->has_irq_frame = true;
            prev->state = THREAD_READY;
            sched_telemetry_on_switch(prev, g_bootstrap, true, now, 0U);
            g_bootstrap->state = THREAD_RUNNING;
            g_current = g_bootstrap;
            g_last_out = prev;
            g_switch_count++;
            if (g_bootstrap->has_irq_frame) {
                g_bootstrap->has_irq_frame = false;
                copy_trap_frame(tf, &g_bootstrap->irq_frame);
            } else {
                unpack_coop_to_trap_frame(g_bootstrap, tf);
            }
        }
        return;
    }

    /* If another READY thread is waiting, preempt current thread (quantum expired). */
    thread_t *next = scheduler_policy_pick_next();
    if (next == (thread_t *)0) {
        return;
    }

    /* Save full interrupted frame inside prev's TCB so .exc_stack can be reused. */
    copy_trap_frame(&prev->irq_frame, tf);
    prev->has_irq_frame = true;

    if (!prev->is_idle && prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
        if (!scheduler_enqueue(prev)) {
            /* Safety fallback: keep prev running if enqueue ever refused. */
            prev->state = THREAD_RUNNING;
            prev->has_irq_frame = false;
            scheduler_enqueue(next);
            return;
        }
        sched_telemetry_on_enqueue(prev, now, thread_queue_count());
    } else if (prev->is_idle && prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
    }

    sched_telemetry_on_switch(prev, next, true, now, thread_queue_count());
    next->state = THREAD_RUNNING;
    g_current = next;
    g_last_out = prev;
    g_switch_count++;

    /* Note: reap any already-exited threads safely while on .exc_stack. */
    scheduler_reap_terminated();

    if (next->has_irq_frame) {
        next->has_irq_frame = false;
        copy_trap_frame(tf, &next->irq_frame);
    } else {
        unpack_coop_to_trap_frame(next, tf);
    }
}