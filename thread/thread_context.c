#include <stdint.h>
#include "thread_context.h"

void thread_context_init(thread_t *thread, void (*trampoline)(void))
{
    uint64_t stack_top = (thread->stack_base + thread->stack_size) & ~0xFULL;
    uint64_t sp = stack_top - THREAD_CONTEXT_FRAME_SIZE;
    uint64_t *frame = (uint64_t *)(uintptr_t)sp;

    for (uint32_t i = 0U; i < 12U; i++) {
        frame[i] = 0ULL;
        thread->saved_registers[i] = 0ULL;
    }

    /* Slot 11 = x30 (LR): first context_switch ret enters trampoline. */
    frame[11] = (uint64_t)(uintptr_t)trampoline;
    thread->saved_registers[11] = frame[11];
    thread->stack_pointer = sp;
}

void thread_context_snapshot(thread_t *thread)
{
    if (thread == (thread_t *)0 || thread->stack_pointer == 0ULL || thread->reap_pending) {
        return;
    }

    const uint64_t *frame = (const uint64_t *)(uintptr_t)thread->stack_pointer;
    for (uint32_t i = 0U; i < 12U; i++) {
        thread->saved_registers[i] = frame[i];
    }
}
