#ifndef ROS_FAULT_REPORT_H
#define ROS_FAULT_REPORT_H

#include <stdint.h>

void ros_report_fault_event(const char *event_type,
                            const char *subsystem,
                            const char *fault_class,
                            const char *case_id,
                            uint64_t addr,
                            uint64_t reg_val,
                            const char *action,
                            const char *detail);

#endif