#ifndef ROS_INTERRUPT_H
#define ROS_INTERRUPT_H

#include <stdint.h>
#include "exception.h"

extern volatile unsigned long kernel_ticks;

void enable_irq(void);
void disable_irq(void);
uint64_t irq_save_disable(void);
void irq_restore(uint64_t saved_daif);
void timer_interrupt_handler(void);
void ros_irq_handler(struct trap_frame *tf);

#endif
