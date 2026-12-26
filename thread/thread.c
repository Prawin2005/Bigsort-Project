#include <stdint.h>
#include <stdbool.h>
#include "thread.h"
#include "thread_context.h"
#include "thread_queue.h"
#include "scheduler.h"
#include "page_allocator.h"
#include "paging.h"
#include "uart.h"

static thread_t g_threads[MAX_THREADS];
static uint64_t g_next_tid = 1ULL;

static void copy_name(char *dst, const char *src, uint32_t max_len)
{
    uint32_t i = 0U;
    if (src != (const char *)0) {
        while (src[i] != '\0' && i + 1U < max_len) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

const char *thread_state_name(thread_state_t state)
{
    switch (state) {
    case THREAD_NEW:        return "NEW";
    case THREAD_READY:      return "READY";
    case THREAD_RUNNING:    return "RUNNING";
    case THREAD_BLOCKED:    return "BLOCKED";
    case THREAD_TERMINATED: return "TERMINATED";
    default:                return "UNKNOWN";
    }
}

static thread_t *alloc_tcb_slot(void)
{
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        if (!g_threads[i].in_use) {
            thread_t *t = &g_threads[i];
            t->id = 0ULL;
            t->stack_pointer = 0ULL;
            t->stack_base = 0ULL;
            t->stack_size = 0ULL;
            for (uint32_t r = 0U; r < 12U; r++) {
                t->saved_registers[r] = 0ULL;
            }
            t->state = THREAD_NEW;
            t->entry = (void (*)(void))0;
            t->address_space = (void *)0;
            t->next = (thread_t *)0;
            t->in_use = true;
            t->in_ready_queue = false;
            t->is_bootstrap = false;
            t->reap_pending = false;
            t->name[0] = '\0';
            return t;
        }
    }
    return (thread_t *)0;
}

thread_t *thread_alloc_bootstrap(void)
{
    thread_t *t = alloc_tcb_slot();
    if (t == (thread_t *)0) {
        return (thread_t *)0;
    }
    t->id = 0ULL;
    t->state = THREAD_RUNNING;
    t->address_space = (void *)(uintptr_t)paging_kernel_l1_table();
    t->is_bootstrap = true;
    copy_name(t->name, "bootstrap", sizeof(t->name));
    return t;
}

thread_t *thread_create_named(const char *name, void (*entry)(void))
{
    if (entry == (void (*)(void))0) {
        return (thread_t *)0;
    }

    thread_t *t = alloc_tcb_slot();
    if (t == (thread_t *)0) {
        return (thread_t *)0;
    }

    uint64_t stack_pa = page_alloc();
    if (stack_pa == 0ULL) {
        t->in_use = false;
        return (thread_t *)0;
    }

    uint64_t *p = (uint64_t *)(uintptr_t)stack_pa;
    for (uint32_t i = 0U; i < (THREAD_STACK_SIZE / 8ULL); i++) {
        p[i] = 0ULL;
    }

    t->id = g_next_tid++;
    t->stack_base = stack_pa;
    t->stack_size = THREAD_STACK_SIZE;
    t->entry = entry;
    t->address_space = (void *)(uintptr_t)paging_kernel_l1_table();
    copy_name(t->name, (name != (const char *)0) ? name : "thread", sizeof(t->name));

    thread_context_init(t, thread_entry_trampoline);

    uart_puts("[R-OS][THREAD] Creating ");
    uart_puts(t->name);
    uart_puts(" (id=");
    uart_put_u64(t->id);
    uart_puts(", sp=");
    uart_put_hex64(t->stack_pointer);
    uart_puts(")\n");

    t->state = THREAD_READY;
    if (!scheduler_enqueue(t)) {
        page_free(stack_pa);
        t->stack_base = 0ULL;
        t->stack_pointer = 0ULL;
        t->state = THREAD_TERMINATED;
        t->in_use = false;
        return (thread_t *)0;
    }

    uart_puts("[R-OS][THREAD] ");
    uart_puts(t->name);
    uart_puts(" state: NEW -> READY\n");
    return t;
}

thread_t *thread_create(void (*entry)(void))
{
    return thread_create_named("thread", entry);
}

void thread_destroy_reaped(thread_t *thread)
{
    if (thread == (thread_t *)0 || !thread->in_use || thread->is_bootstrap) {
        return;
    }

    if (thread->stack_base != 0ULL) {
        page_free(thread->stack_base);
        thread->stack_base = 0ULL;
    }

    thread->id = 0ULL;
    thread->stack_pointer = 0ULL;
    for (uint32_t r = 0U; r < 12U; r++) {
        thread->saved_registers[r] = 0ULL;
    }
    thread->state = THREAD_TERMINATED;
    thread->entry = (void (*)(void))0;
    thread->address_space = (void *)0;
    thread->reap_pending = false;
    thread->in_ready_queue = false;
    thread->next = (thread_t *)0;
    thread->in_use = false;
}

void scheduler_reap_terminated(void)
{
    thread_t *cur = scheduler_current();
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        thread_t *t = &g_threads[i];
        if (t->in_use && t->reap_pending && t->state == THREAD_TERMINATED && t != cur) {
            thread_destroy_reaped(t);
        }
    }
}

void thread_bootstrap_enter(void)
{
    /* Snapshot previous context and reclaim any exited thread on this new stack. */
    scheduler_finish_switch();

    thread_t *cur = scheduler_current();
    if (cur != (thread_t *)0 && cur->entry != (void (*)(void))0) {
        cur->entry();
    }

    thread_exit();
}

void thread_yield(void)
{
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->state != THREAD_RUNNING) {
        return;
    }

    uart_puts("[R-OS][THREAD] ");
    uart_puts(cur->name);
    uart_puts(" yielding\n");

    cur->state = THREAD_READY;
    if (!scheduler_enqueue(cur)) {
        cur->state = THREAD_RUNNING;
        return;
    }
    uart_puts("[R-OS][SCHED] ");
    uart_puts(cur->name);
    uart_puts(": RUNNING -> READY\n");

    scheduler_schedule();
}

void thread_block(void)
{
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->state != THREAD_RUNNING) {
        return;
    }

    cur->state = THREAD_BLOCKED;
    uart_puts("[R-OS][SCHED] ");
    uart_puts(cur->name);
    uart_puts(": RUNNING -> BLOCKED\n");

    scheduler_schedule();
}

bool thread_wake_checked(thread_t *thread)
{
    if (thread == (thread_t *)0 || !thread->in_use || thread->state != THREAD_BLOCKED) {
        return false;
    }

    uart_puts("[R-OS][THREAD] Wake ");
    uart_puts(thread->name);
    uart_puts("\n");

    thread->state = THREAD_READY;
    if (!scheduler_enqueue(thread)) {
        thread->state = THREAD_BLOCKED;
        return false;
    }

    uart_puts("[R-OS][SCHED] ");
    uart_puts(thread->name);
    uart_puts(": BLOCKED -> READY\n");
    return true;
}

void thread_wake(thread_t *thread)
{
    if (!thread_wake_checked(thread)) {
        uart_puts("[R-OS][THREAD] Rejected invalid wake request\n");
    }
}

void thread_exit(void)
{
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->state != THREAD_RUNNING) {
        return;
    }

    uart_puts("[R-OS][THREAD] ");
    uart_puts(cur->name);
    uart_puts(" exiting\n");

    cur->state = THREAD_TERMINATED;
    cur->reap_pending = true;
    uart_puts("[R-OS][THREAD] ");
    uart_puts(cur->name);
    uart_puts(" state: RUNNING -> TERMINATED\n");

    scheduler_schedule();

    /* Never reached for a normal terminating thread. */
    while (1) {
        __asm__ volatile("wfe");
    }
}
