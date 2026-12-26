#include <stdint.h>
#include <stdbool.h>
#include "thread_queue.h"

static thread_t *g_head = (thread_t *)0;
static thread_t *g_tail = (thread_t *)0;
static uint32_t g_count = 0U;

void thread_queue_init(void)
{
    g_head = (thread_t *)0;
    g_tail = (thread_t *)0;
    g_count = 0U;
}

bool thread_queue_contains(const thread_t *thread)
{
    const thread_t *cur = g_head;
    while (cur != (const thread_t *)0) {
        if (cur == thread) {
            return true;
        }
        cur = cur->next;
    }
    return false;
}

bool scheduler_enqueue(thread_t *thread)
{
    if (thread == (thread_t *)0 || !thread->in_use) {
        return false;
    }

    /* Only READY threads may enter the runnable FIFO queue; prevent duplicates. */
    if (thread->state != THREAD_READY || thread->in_ready_queue || thread_queue_contains(thread)) {
        return false;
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
    return true;
}

thread_t *scheduler_dequeue(void)
{
    if (g_head == (thread_t *)0) {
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
    return t;
}

uint32_t thread_queue_count(void)
{
    return g_count;
}
