#include <stdint.h>
#include <stdbool.h>
#include "thread_queue.h"
#include "interrupt.h"

static thread_t *g_head = (thread_t *)0;
static thread_t *g_tail = (thread_t *)0;
static uint32_t g_count = 0U;

void thread_queue_init(void)
{
    uint64_t flags = irq_save_disable();
    g_head = (thread_t *)0;
    g_tail = (thread_t *)0;
    g_count = 0U;
    irq_restore(flags);
}

bool thread_queue_contains(const thread_t *thread)
{
    uint64_t flags = irq_save_disable();
    const thread_t *cur = g_head;
    bool found = false;
    while (cur != (const thread_t *)0) {
        if (cur == thread) {
            found = true;
            break;
        }
        cur = cur->next;
    }
    irq_restore(flags);
    return found;
}

bool scheduler_enqueue(thread_t *thread)
{
    if (thread == (thread_t *)0 || !thread->in_use || thread->is_idle) {
        return false;
    }

    uint64_t flags = irq_save_disable();

    /* Only READY threads may enter the runnable FIFO queue; prevent duplicates. */
    if (thread->state != THREAD_READY || thread->in_ready_queue) {
        irq_restore(flags);
        return false;
    }

    thread_t *scan = g_head;
    while (scan != (thread_t *)0) {
        if (scan == thread) {
            irq_restore(flags);
            return false;
        }
        scan = scan->next;
    }

    thread->next = (thread_t *)0;
    if (g_tail == (thread_t *)0) {
        g_head = thread;
        g_tail = thread;
    } else {
        g_tail->next = thread;
        g_tail = thread;
    }

    thread->in_ready_queue = true;
    g_count++;
    irq_restore(flags);
    return true;
}

thread_t *scheduler_dequeue(void)
{
    uint64_t flags = irq_save_disable();
    if (g_head == (thread_t *)0) {
        irq_restore(flags);
        return (thread_t *)0;
    }

    thread_t *t = g_head;
    g_head = t->next;
    if (g_head == (thread_t *)0) {
        g_tail = (thread_t *)0;
    }

    t->next = (thread_t *)0;
    t->in_ready_queue = false;
    if (g_count > 0U) {
        g_count--;
    }
    irq_restore(flags);
    return t;
}

bool scheduler_remove(thread_t *thread)
{
    if (thread == (thread_t *)0) {
        return false;
    }

    uint64_t flags = irq_save_disable();
    thread_t *prev = (thread_t *)0;
    thread_t *cur = g_head;

    while (cur != (thread_t *)0) {
        if (cur == thread) {
            if (prev == (thread_t *)0) {
                g_head = cur->next;
            } else {
                prev->next = cur->next;
            }
            if (g_tail == cur) {
                g_tail = prev;
            }
            cur->next = (thread_t *)0;
            cur->in_ready_queue = false;
            if (g_count > 0U) {
                g_count--;
            }
            irq_restore(flags);
            return true;
        }
        prev = cur;
        cur = cur->next;
    }

    irq_restore(flags);
    return false;
}

bool scheduler_queue_empty(void)
{
    uint64_t flags = irq_save_disable();
    bool empty = (g_head == (thread_t *)0);
    irq_restore(flags);
    return empty;
}

uint32_t thread_queue_count(void)
{
    uint64_t flags = irq_save_disable();
    uint32_t count = g_count;
    irq_restore(flags);
    return count;
}
