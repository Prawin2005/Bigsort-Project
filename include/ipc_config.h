#ifndef ROS_IPC_CONFIG_H
#define ROS_IPC_CONFIG_H

/* Day 08 POC bounds (all configurable, strictly enforced inside the kernel). */
#define ROS_IPC_MAX_PAYLOAD     256U
#define ROS_IPC_QUEUE_CAPACITY  16U
#define ROS_IPC_MAX_ENDPOINTS   8U
#define ROS_IPC_MAX_HANDLES     32U
#define ROS_IPC_MAX_TXNS        32U
#define ROS_IPC_MAX_WAITERS     32U

/* Two 4 KB pages hold 16 message slots (8 slots/page) without requiring contiguity. */
#define ROS_IPC_SLOTS_PER_PAGE  8U
#define ROS_IPC_QUEUE_PAGES     2U

#endif