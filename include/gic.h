#ifndef ROS_GIC_H
#define ROS_GIC_H

#include <stdint.h>

/* QEMU virt GICv2 memory map & ARM Generic Virtual Timer PPI */
#define GIC_DIST_BASE      0x08000000UL
#define GIC_CPU_BASE       0x08010000UL
#define GIC_TIMER_PPI_ID   27U
#define GIC_SPURIOUS_MIN   1020U

void gic_init(void);
unsigned int gic_acknowledge(void);
void gic_end_interrupt(unsigned int raw_iar);

#endif
