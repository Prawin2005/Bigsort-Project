#ifndef ROS_SCHEDULER_H
#define ROS_SCHEDULER_H

#include <stdint.h>
#include "exception.h"
#include "thread.h"
#include "thread_queue.h"

void scheduler_init(void);
void scheduler_init_quiet(int quiet);
void scheduler_start(void);
void scheduler_start_preemptive(void);
void scheduler_schedule(void);
void scheduler_irq_tick(struct trap_frame *tf);
void scheduler_reap_terminated(void);
void scheduler_finish_switch(void);
void scheduler_set_preempt_mode(int enabled);
void scheduler_set_rearm_on_voluntary(int enabled);
int scheduler_preempt_active(void);
int scheduler_is_quiet(void);
void scheduler_set_quiet(int quiet);
thread_t *scheduler_current(void);
thread_t *scheduler_idle_thread(void);
void scheduler_set_current(thread_t *thread);
uint64_t scheduler_switch_count(void);

#endif
