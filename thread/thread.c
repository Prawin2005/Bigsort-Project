#include <stdint.h>
#include <stdbool.h>
#include "thread.h"
#include "thread_context.h"
#include "thread_queue.h"
#include "scheduler.h"
#include "scheduler_telemetry.h"
#include "ipc.h"
#include "interrupt.h"
#include "timer.h"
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

const char *workload_type_name(workload_type_t type)
{
    switch (type) {
    case WORKLOAD_INTERACTIVE:  return "INTERACTIVE";
    case WORKLOAD_CPU_BOUND:    return "CPU_BOUND";
    case WORKLOAD_MEMORY_BOUND: return "MEMORY_BOUND";
    case WORKLOAD_IO_BOUND:     return "IO_BOUND";
    case WORKLOAD_BACKGROUND:   return "BACKGROUND";
    default:                    return "UNKNOWN";
    }
}

static void zero_meta(thread_meta_t *m, workload_type_t wl, uint32_t prio, uint64_t now_tick)
{
    m->workload_type = wl;
    m->base_priority = prio;
    m->classification_valid = false;
    m->created_tick = now_tick;
    m->first_ready_tick = 0ULL;
    m->ready_since_tick = 0ULL;
    m->run_start_tick = 0ULL;
    m->first_response_ticks = 0ULL;
    m->has_first_response = false;
    m->cpu_runtime_ticks = 0ULL;
    m->waiting_ticks = 0ULL;
    m->completion_ticks = 0ULL;
    m->preemptions = 0ULL;
    m->context_switches = 0ULL;
    m->wake_at_tick = 0ULL;
}

static void zero_irq_frame(struct trap_frame *tf)
{
    for (uint32_t i = 0U; i < 31U; i++) {
        tf->x[i] = 0ULL;
    }
    tf->elr = 0ULL;
    tf->spsr = 0ULL;
    tf->orig_sp = 0ULL;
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
            zero_irq_frame(&t->irq_frame);
            t->has_irq_frame = false;
            t->state = THREAD_NEW;
            t->entry = (void (*)(void))0;
            t->address_space = (void *)0;
            t->next = (thread_t *)0;
            t->in_use = true;
            t->in_ready_queue = false;
            t->is_bootstrap = false;
            t->is_idle = false;
            t->reap_pending = false;
            t->name[0] = '\0';
            zero_meta(&t->meta, WORKLOAD_UNKNOWN, 0U, 0ULL);
            return t;
        }
    }
    return (thread_t *)0;
}

thread_t *thread_alloc_bootstrap(void)
{
    uint64_t flags = irq_save_disable();
    thread_t *t = alloc_tcb_slot();
    if (t != (thread_t *)0) {
        t->id = 0ULL;
        t->state = THREAD_RUNNING;
        t->address_space = (void *)(uintptr_t)paging_kernel_l1_table();
        t->is_bootstrap = true;
        copy_name(t->name, "bootstrap", sizeof(t->name));
    }
    irq_restore(flags);
    return t;
}

thread_t *thread_alloc_idle(void (*entry)(void))
{
    if (entry == (void (*)(void))0) {
        return (thread_t *)0;
    }

    uint64_t flags = irq_save_disable();
    thread_t *t = alloc_tcb_slot();
    if (t == (thread_t *)0) {
        irq_restore(flags);
        return (thread_t *)0;
    }

    uint64_t stack_pa = page_alloc();
    if (stack_pa == 0ULL) {
        t->in_use = false;
        irq_restore(flags);
        return (thread_t *)0;
    }

    uint64_t *p = (uint64_t *)(uintptr_t)stack_pa;
    for (uint32_t i = 0U; i < (THREAD_STACK_SIZE / 8ULL); i++) {
        p[i] = 0ULL;
    }

    t->id = 0xFFFEULL;
    t->stack_base = stack_pa;
    t->stack_size = THREAD_STACK_SIZE;
    t->entry = entry;
    t->address_space = (void *)(uintptr_t)paging_kernel_l1_table();
    t->is_idle = true;
    t->state = THREAD_READY;
    copy_name(t->name, "idle", sizeof(t->name));
    zero_meta(&t->meta, WORKLOAD_BACKGROUND, 0U, timer_read_counter());
    thread_context_init(t, thread_entry_trampoline);

    irq_restore(flags);
    return t;
}

thread_t *thread_get_by_id(uint64_t id)
{
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        if (g_threads[i].in_use && g_threads[i].id == id) {
            return &g_threads[i];
        }
    }
    return (thread_t *)0;
}

thread_t *thread_create_workload(const char *name, void (*entry)(void),
                                 workload_type_t workload, uint32_t base_priority)
{
    if (entry == (void (*)(void))0) {
        return (thread_t *)0;
    }

    uint64_t flags = irq_save_disable();
    thread_t *t = alloc_tcb_slot();
    if (t == (thread_t *)0) {
        irq_restore(flags);
        return (thread_t *)0;
    }

    uint64_t stack_pa = page_alloc();
    if (stack_pa == 0ULL) {
        t->in_use = false;
        irq_restore(flags);
        return (thread_t *)0;
    }

    uint64_t *p = (uint64_t *)(uintptr_t)stack_pa;
    for (uint32_t i = 0U; i < (THREAD_STACK_SIZE / 8ULL); i++) {
        p[i] = 0ULL;
    }

    uint64_t now = timer_read_counter();
    t->id = g_next_tid++;
    t->stack_base = stack_pa;
    t->stack_size = THREAD_STACK_SIZE;
    t->entry = entry;
    t->address_space = (void *)(uintptr_t)paging_kernel_l1_table();
    copy_name(t->name, (name != (const char *)0) ? name : "thread", sizeof(t->name));
    zero_meta(&t->meta, workload, base_priority, now);

    thread_context_init(t, thread_entry_trampoline);

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] Creating ");
        uart_puts(t->name);
        uart_puts(" (id=");
        uart_put_u64(t->id);
        uart_puts(", sp=");
        uart_put_hex64(t->stack_pointer);
        uart_puts(")\n");
    }

    t->state = THREAD_READY;
    if (!scheduler_enqueue(t)) {
        page_free(stack_pa);
        t->stack_base = 0ULL;
        t->stack_pointer = 0ULL;
        t->state = THREAD_TERMINATED;
        t->in_use = false;
        irq_restore(flags);
        return (thread_t *)0;
    }

    sched_telemetry_on_enqueue(t, now, thread_queue_count());
    sched_telemetry_record_event(SCHED_EV_READY, t->id, thread_queue_count(), now);

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] ");
        uart_puts(t->name);
        uart_puts(" state: NEW -> READY\n");
    }

    irq_restore(flags);
    return t;
}

thread_t *thread_create_named(const char *name, void (*entry)(void))
{
    return thread_create_workload(name, entry, WORKLOAD_UNKNOWN, 0U);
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
    zero_irq_frame(&thread->irq_frame);
    thread->has_irq_frame = false;
    thread->state = THREAD_TERMINATED;
    thread->entry = (void (*)(void))0;
    thread->address_space = (void *)0;
    thread->reap_pending = false;
    thread->in_ready_queue = false;
    thread->is_idle = false;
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

void thread_check_timed_wakeups(uint64_t now_tick)
{
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        thread_t *t = &g_threads[i];
        if (t->in_use && !t->is_bootstrap && !t->is_idle &&
            t->state == THREAD_BLOCKED &&
            t->meta.wake_at_tick != 0ULL &&
            now_tick >= t->meta.wake_at_tick) {
            t->meta.wake_at_tick = 0ULL;
            t->state = THREAD_READY;
            if (scheduler_enqueue(t)) {
                sched_telemetry_on_enqueue(t, now_tick, thread_queue_count());
                sched_telemetry_record_event(SCHED_EV_WAKE, t->id, thread_queue_count(), now_tick);
            } else {
                t->state = THREAD_BLOCKED;
            }
        }
    }
}

bool thread_has_active_non_special(void)
{
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        thread_t *t = &g_threads[i];
        if (t->in_use && !t->is_bootstrap && !t->is_idle &&
            t->state != THREAD_TERMINATED && !t->reap_pending) {
            return true;
        }
    }
    return false;
}

bool thread_has_blocked_threads(void)
{
    for (uint32_t i = 0U; i < MAX_THREADS; i++) {
        thread_t *t = &g_threads[i];
        if (t->in_use && !t->is_bootstrap && !t->is_idle &&
            t->state == THREAD_BLOCKED) {
            return true;
        }
    }
    return false;
}

void thread_bootstrap_enter(void)
{
    /* Always finish switch and reap terminated stacks with IRQs masked. */
    disable_irq();
    scheduler_finish_switch();

    if (scheduler_preempt_active()) {
        enable_irq();
    }

    thread_t *cur = scheduler_current();
    if (cur != (thread_t *)0 && cur->entry != (void (*)(void))0) {
        cur->entry();
    }

    thread_exit();
}

void thread_yield(void)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle || cur->state != THREAD_RUNNING) {
        irq_restore(flags);
        return;
    }

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] ");
        uart_puts(cur->name);
        uart_puts(" yielding\n");
    }

    cur->state = THREAD_READY;
    if (!scheduler_enqueue(cur)) {
        cur->state = THREAD_RUNNING;
        irq_restore(flags);
        return;
    }

    uint64_t now = timer_read_counter();
    sched_telemetry_on_enqueue(cur, now, thread_queue_count());
    sched_telemetry_record_event(SCHED_EV_YIELD, cur->id, thread_queue_count(), now);

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][SCHED] ");
        uart_puts(cur->name);
        uart_puts(": RUNNING -> READY\n");
    }

    scheduler_schedule();
    irq_restore(flags);
}

void thread_block(void)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle || cur->state != THREAD_RUNNING) {
        irq_restore(flags);
        return;
    }

    cur->state = THREAD_BLOCKED;
    scheduler_remove(cur);
    sched_telemetry_record_event(SCHED_EV_BLOCK, cur->id, thread_queue_count(), timer_read_counter());

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][SCHED] ");
        uart_puts(cur->name);
        uart_puts(": RUNNING -> BLOCKED\n");
    }

    scheduler_schedule();
    irq_restore(flags);
}

void thread_sleep_ticks(uint64_t delta_ticks)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle || cur->state != THREAD_RUNNING) {
        irq_restore(flags);
        return;
    }

    uint64_t now = timer_read_counter();
    cur->meta.wake_at_tick = now + delta_ticks;
    cur->state = THREAD_BLOCKED;
    scheduler_remove(cur);
    sched_telemetry_record_event(SCHED_EV_BLOCK, cur->id, thread_queue_count(), now);

    scheduler_schedule();
    irq_restore(flags);
}

bool thread_wake_checked(thread_t *thread)
{
    uint64_t flags = irq_save_disable();
    if (thread == (thread_t *)0 || !thread->in_use || thread->is_idle || thread->state != THREAD_BLOCKED) {
        irq_restore(flags);
        return false;
    }

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] Wake ");
        uart_puts(thread->name);
        uart_puts("\n");
    }

    thread->meta.wake_at_tick = 0ULL;
    thread->state = THREAD_READY;
    if (!scheduler_enqueue(thread)) {
        thread->state = THREAD_BLOCKED;
        irq_restore(flags);
        return false;
    }

    uint64_t now = timer_read_counter();
    sched_telemetry_on_enqueue(thread, now, thread_queue_count());
    sched_telemetry_record_event(SCHED_EV_WAKE, thread->id, thread_queue_count(), now);

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][SCHED] ");
        uart_puts(thread->name);
        uart_puts(": BLOCKED -> READY\n");
    }

    irq_restore(flags);
    return true;
}

void thread_wake(thread_t *thread)
{
    if (!thread_wake_checked(thread)) {
        if (!scheduler_is_quiet()) {
            uart_puts("[R-OS][THREAD] Rejected invalid wake request\n");
        }
    }
}

void thread_exit(void)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle || cur->state != THREAD_RUNNING) {
        irq_restore(flags);
        return;
    }

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] ");
        uart_puts(cur->name);
        uart_puts(" exiting\n");
    }

    ipc_cleanup_thread(cur->id);
    cur->state = THREAD_TERMINATED;
    cur->reap_pending = true;
    scheduler_remove(cur);
    sched_telemetry_on_exit(cur, timer_read_counter(), thread_queue_count());

    if (!scheduler_is_quiet()) {
        uart_puts("[R-OS][THREAD] ");
        uart_puts(cur->name);
        uart_puts(" state: RUNNING -> TERMINATED\n");
    }

    scheduler_schedule();
    irq_restore(flags);

    /* Never reached for a normal terminating thread. */
    while (1) {
        __asm__ volatile("wfe");
    }
}