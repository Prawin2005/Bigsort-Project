#ifndef ROS_IPC_TYPES_H
#define ROS_IPC_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "ipc_config.h"

/* Target ABI: AArch64 little-endian, fixed-width natural-aligned fields, no user pointers. */
#define ROS_IPC_VERSION_1       0x0001U

/* Stable service interface IDs */
#define ROS_IPC_IFACE_ADD       0x0001U
#define ROS_IPC_IFACE_ECHO      0x0002U

/* Supported message types */
#define ROS_IPC_MSG_ADD_REQ     0x0001U
#define ROS_IPC_MSG_ADD_RESP    0x0002U
#define ROS_IPC_MSG_BYTES_REQ   0x0003U
#define ROS_IPC_MSG_BYTES_RESP  0x0004U

/* Allowed header flags */
#define ROS_IPC_FLAG_NONE       0x0000U
#define ROS_IPC_FLAG_REPLY      0x0001U
#define ROS_IPC_FLAG_VALID_MASK 0x0001U

/* Explicit endpoint rights */
#define IPC_RIGHT_SEND          (1U << 0)
#define IPC_RIGHT_RECEIVE       (1U << 1)
#define IPC_RIGHT_MANAGE        (1U << 2)
#define IPC_RIGHT_ALL           (IPC_RIGHT_SEND | IPC_RIGHT_RECEIVE | IPC_RIGHT_MANAGE)

/* Deadline sentinel values (in CNTVCT_EL0 monotonic tick domain). */
#define ROS_IPC_NONBLOCKING     0ULL
#define ROS_IPC_WAIT_FOREVER    0xFFFFFFFFFFFFFFFFULL

typedef struct {
    uint16_t interface_id;
    uint16_t version;
    uint16_t message_type;
    uint16_t flags;
    uint32_t request_id;
    uint32_t payload_length;
} ros_ipc_header_t;

typedef struct {
    uint32_t value_a;
    uint32_t value_b;
} ros_add_request_t;

typedef struct {
    int32_t result;
    int32_t status;
} ros_add_response_t;

typedef enum {
    IPC_EP_CREATED = 0,
    IPC_EP_ACTIVE,
    IPC_EP_CLOSING,
    IPC_EP_CLOSED
} ros_ipc_ep_state_t;

/* Opaque kernel-issued handle (slot + generation + owner-checked rights). */
typedef struct {
    uint16_t slot;
    uint16_t generation;
    uint32_t rights;
} ros_ipc_handle_t;

/* Kernel-issued correlation token allowing only the receiving server to reply to a txn. */
typedef struct {
    uint16_t txn_slot;
    uint16_t txn_gen;
    uint32_t request_id;
    uint64_t client_tid;
} ros_ipc_reply_token_t;

typedef struct {
    uint64_t sent_count;
    uint64_t recv_count;
    uint64_t rejected_count;
    uint64_t timeout_count;
    uint64_t cancelled_count;
    uint32_t max_queue_depth;
} ros_ipc_counters_t;

#endif