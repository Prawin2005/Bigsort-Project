#ifndef ROS_INTERRUPT_H
#define ROS_INTERRUPT_H

#include "exception.h"

extern volatile unsigned long kernel_ticks;

void enable_irq(void);
void disable_irq(void);
void timer_interrupt_handler(void);
void ros_irq_handler(struct trap_frame *tf);

#endif
