#ifndef ROS_TIMER_H
#define ROS_TIMER_H

#include <stdint.h>

void timer_init(void);
void timer_set_interval_ticks(unsigned long ticks);
void timer_set_quantum_ms(uint32_t quantum_ms);
void timer_quiet_mode(int enabled);
unsigned long timer_frequency(void);
unsigned long timer_interval_ticks(void);
uint64_t timer_read_counter(void);
uint64_t timer_ticks_to_us(uint64_t ticks);
void timer_set(unsigned long ticks);
void timer_rearm(void);

#endif
