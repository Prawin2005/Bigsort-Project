#include <stdint.h>
#include "scheduler.h"
#include "thread_context.h"
#include "uart.h"

static thread_t *g_current = (thread_t *)0;
static thread_t *g_bootstrap = (thread_t *)0;
static thread_t *g_last_out = (thread_t *)0;
static uint64_t g_switch_count = 0ULL;

void scheduler_init(void)
{
    thread_queue_init();
    g_current = (thread_t *)0;
    g_bootstrap = thread_alloc_bootstrap();
    g_last_out = (thread_t *)0;
    g_switch_count = 0ULL;
    uart_puts("[R-OS][SCHED] Scheduler initialized\n");
}

thread_t *scheduler_current(void)
{
    return g_current;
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
    if (g_last_out != (thread_t *)0 && !g_last_out->reap_pending && g_last_out->in_use) {
        thread_context_snapshot(g_last_out);
    }
    g_last_out = (thread_t *)0;
    scheduler_reap_terminated();
}

void scheduler_start(void)
{
    if (g_bootstrap == (thread_t *)0) {
        return;
    }

    g_current = g_bootstrap;
    g_bootstrap->state = THREAD_RUNNING;

    if (thread_queue_count() == 0U) {
        return;
    }

    scheduler_schedule();

    /* Returned here after all runnable threads exited or blocked cleanly. */
    scheduler_finish_switch();
}

void scheduler_schedule(void)
{
    thread_t *prev = g_current;
    thread_t *next = scheduler_dequeue();

    if (next == (thread_t *)0) {
        if (prev != (thread_t *)0 && prev->state == THREAD_RUNNING && !prev->is_bootstrap) {
            /* Keep running current thread if nothing else is ready. */
            return;
        }
        next = g_bootstrap;
        if (next == (thread_t *)0 || next == prev) {
            return;
        }
    }

    if (next == prev) {
        prev->state = THREAD_RUNNING;
        return;
    }

    if (prev != (thread_t *)0 && !prev->is_bootstrap && !prev->reap_pending) {
        uart_puts("[R-OS][CTX] Saving ");
        uart_puts(prev->name);
        uart_puts(" context\n");
    }

    if (!next->is_bootstrap) {
        uart_puts("[R-OS][CTX] Restoring ");
        uart_puts(next->name);
        uart_puts(" context\n");
        uart_puts("[R-OS][SCHED] ");
        uart_puts(next->name);
        uart_puts(": READY -> RUNNING\n");
    } else {
        uart_puts("[R-OS][SCHED] Ready queue empty; returning to kernel bootstrap\n");
    }

    next->state = THREAD_RUNNING;
    g_current = next;
    g_last_out = prev;
    g_switch_count++;

    uint64_t *old_sp = (prev != (thread_t *)0) ? &prev->stack_pointer : (uint64_t *)0;
    context_switch(old_sp, next->stack_pointer);

    /* Resumed on this thread's stack. Snapshot previous context & reap exited threads. */
    scheduler_finish_switch();
}
