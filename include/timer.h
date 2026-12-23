#ifndef ROS_TIMER_H
#define ROS_TIMER_H

#include <stdint.h>

void timer_init(void);
unsigned long timer_frequency(void);
unsigned long timer_interval_ticks(void);
uint64_t timer_read_counter(void);
void timer_set(unsigned long ticks);
void timer_rearm(void);

#endif
