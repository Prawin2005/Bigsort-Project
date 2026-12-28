#ifndef THREAD_QUEUE_H
#define THREAD_QUEUE_H

#include <stdbool.h>
#include <stdint.h>
#include "thread.h"

void thread_queue_init(void);
bool scheduler_enqueue(thread_t *thread);
thread_t *scheduler_dequeue(void);
bool scheduler_remove(thread_t *thread);
bool scheduler_queue_empty(void);
bool thread_queue_contains(const thread_t *thread);
uint32_t thread_queue_count(void);

#endif
