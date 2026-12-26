#ifndef THREAD_H
#define THREAD_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_THREADS       16U
#define THREAD_STACK_SIZE 4096ULL /* 1 x 4 KB page per kernel thread */

typedef enum {
    THREAD_NEW,
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_BLOCKED,
    THREAD_TERMINATED
} thread_state_t;

typedef struct thread {
    uint64_t id;
    uint64_t stack_pointer;
    uint64_t stack_base;
    uint64_t stack_size;
    uint64_t saved_registers[12]; /* Snapshot of x19..x28, x29, x30 */
    thread_state_t state;
    void (*entry)(void);
    void *address_space;
    struct thread *next;
    bool in_use;
    bool in_ready_queue;
    bool is_bootstrap;
    bool reap_pending;
    char name[16];
} thread_t;

thread_t *thread_create(void (*entry)(void));
thread_t *thread_create_named(const char *name, void (*entry)(void));
thread_t *thread_alloc_bootstrap(void);
void thread_destroy_reaped(thread_t *thread);
const char *thread_state_name(thread_state_t state);

void thread_exit(void);
void thread_yield(void);
void thread_block(void);
void thread_wake(thread_t *thread);
bool thread_wake_checked(thread_t *thread);

/* Entry bootstrap called by arch/arm64/thread_entry.S */
void thread_bootstrap_enter(void);

#endif
