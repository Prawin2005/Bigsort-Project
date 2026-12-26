#ifndef ROS_SCHEDULER_H
#define ROS_SCHEDULER_H

#include <stdint.h>
#include "thread.h"
#include "thread_queue.h"

void scheduler_init(void);
void scheduler_start(void);
void scheduler_schedule(void);
void scheduler_reap_terminated(void);
void scheduler_finish_switch(void);
thread_t *scheduler_current(void);
void scheduler_set_current(thread_t *thread);
uint64_t scheduler_switch_count(void);

#endif
