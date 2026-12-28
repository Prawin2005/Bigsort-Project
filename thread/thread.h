#ifndef THREAD_H
#define THREAD_H

#include <stdint.h>
#include <stdbool.h>
#include "exception.h"

#define MAX_THREADS       16U
#define THREAD_STACK_SIZE 4096ULL /* 1 x 4 KB page per kernel thread */

typedef enum {
    THREAD_NEW,
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_BLOCKED,
    THREAD_TERMINATED
} thread_state_t;

typedef enum {
    WORKLOAD_INTERACTIVE = 0,
    WORKLOAD_CPU_BOUND,
    WORKLOAD_MEMORY_BOUND,
    WORKLOAD_IO_BOUND,
    WORKLOAD_BACKGROUND,
    WORKLOAD_UNKNOWN
} workload_type_t;

typedef struct {
    workload_type_t workload_type;
    uint32_t base_priority;
    bool classification_valid;
    uint64_t created_tick;
    uint64_t first_ready_tick;
    uint64_t ready_since_tick;
    uint64_t run_start_tick;
    uint64_t first_response_ticks;
    bool has_first_response;
    uint64_t cpu_runtime_ticks;
    uint64_t waiting_ticks;
    uint64_t completion_ticks;
    uint64_t preemptions;
    uint64_t context_switches;
    uint64_t wake_at_tick;
} thread_meta_t;

typedef struct thread {
    uint64_t id;
    uint64_t stack_pointer;
    uint64_t stack_base;
    uint64_t stack_size;
    uint64_t saved_registers[12]; /* Snapshot of cooperative x19..x28, x29, x30 */
    struct trap_frame irq_frame;  /* Full EL1h interrupt frame when preempted by IRQ */
    bool has_irq_frame;
    thread_state_t state;
    void (*entry)(void);
    void *address_space;
    struct thread *next;
    bool in_use;
    bool in_ready_queue;
    bool is_bootstrap;
    bool is_idle;
    bool reap_pending;
    char name[16];
    thread_meta_t meta;
} thread_t;

thread_t *thread_create(void (*entry)(void));
thread_t *thread_create_named(const char *name, void (*entry)(void));
thread_t *thread_create_workload(const char *name, void (*entry)(void),
                                 workload_type_t workload, uint32_t base_priority);
thread_t *thread_alloc_bootstrap(void);
thread_t *thread_alloc_idle(void (*entry)(void));
thread_t *thread_get_by_id(uint64_t id);
void thread_destroy_reaped(thread_t *thread);
const char *thread_state_name(thread_state_t state);
const char *workload_type_name(workload_type_t type);
void thread_check_timed_wakeups(uint64_t now_tick);
bool thread_has_active_non_special(void);
bool thread_has_blocked_threads(void);

void thread_exit(void);
void thread_yield(void);
void thread_block(void);
void thread_sleep_ticks(uint64_t delta_ticks);
void thread_wake(thread_t *thread);
bool thread_wake_checked(thread_t *thread);

/* Entry bootstrap called by arch/arm64/thread_entry.S */
void thread_bootstrap_enter(void);

#endif
