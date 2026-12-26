#ifndef THREAD_CONTEXT_H
#define THREAD_CONTEXT_H

#include <stdint.h>
#include "thread.h"

/* 12 callee-saved registers: x19..x28, x29 (FP), x30 (LR) = 96 bytes (16-byte aligned). */
#define THREAD_CONTEXT_FRAME_SIZE 96ULL

void thread_context_init(thread_t *thread, void (*trampoline)(void));
void thread_context_snapshot(thread_t *thread);

/* Implemented in arch/arm64/context_switch.S */
extern void context_switch(uint64_t *old_sp, uint64_t new_sp);
/* Implemented in arch/arm64/thread_entry.S */
extern void thread_entry_trampoline(void);

#endif
