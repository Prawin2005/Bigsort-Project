#ifndef ROS_IPC_INTERNAL_H
#define ROS_IPC_INTERNAL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "ipc.h"
#include "thread.h"

/* Exactly 288 bytes per slot (16B header + 256B payload + 16B metadata) -> 8 slots/4KB page. */
typedef struct {
    uint32_t total_len;
    uint32_t txn_slot;
    uint32_t txn_gen;
    uint32_t reserved;
    uint8_t  data[sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD];
} ipc_msg_slot_t;

typedef struct {
    uint64_t pages[ROS_IPC_QUEUE_PAGES];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    uint32_t max_depth;
} ipc_queue_t;

typedef struct {
    bool in_use;
    uint32_t endpoint_id;
    uint64_t owner_tid;
    uint32_t permissions;
    uint32_t ref_count;
    ros_ipc_ep_state_t state;
    ipc_queue_t queue;
} ipc_endpoint_t;

typedef struct {
    bool in_use;
    uint16_t generation;
    uint16_t ep_slot;
    uint64_t owner_tid; /* 0 = kernel-shared handle; else pinned to thread ID */
    uint32_t rights;
} ipc_handle_entry_t;

typedef enum {
    IPC_WAIT_NONE = 0,
    IPC_WAIT_SEND,
    IPC_WAIT_RECV,
    IPC_WAIT_REPLY
} ipc_wait_kind_t;

typedef enum {
    IPC_OP_FREE = 0,
    IPC_OP_PENDING,
    IPC_OP_COMPLETED,
    IPC_OP_TIMED_OUT,
    IPC_OP_CANCELLED,
    IPC_OP_CLOSED
} ipc_op_state_t;

typedef struct {
    bool active;
    ipc_wait_kind_t kind;
    ipc_op_state_t op_state;
    uint16_t ep_slot;
    uint16_t txn_slot;
    uint32_t request_id;
    uint64_t deadline;
    thread_t *thread;
    ros_ipc_status_t result;
} ipc_waiter_t;

typedef struct {
    bool in_use;
    uint16_t generation;
    uint16_t ep_slot;
    uint32_t request_id;
    uint64_t client_tid;
    uint64_t deadline;
    ipc_op_state_t state;
    uint32_t reply_len;
    uint8_t reply_data[sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD];
    int32_t waiter_slot;
} ipc_txn_t;

/* Shared kernel IPC counters (ipc_endpoint.c) */
extern ros_ipc_counters_t g_ipc_counters;

/* ipc_queue.c */
ros_ipc_status_t ipc_queue_init(ipc_queue_t *q);
void ipc_queue_destroy(ipc_queue_t *q);
bool ipc_queue_is_empty(const ipc_queue_t *q);
bool ipc_queue_is_full(const ipc_queue_t *q);
uint32_t ipc_queue_count(const ipc_queue_t *q);
ros_ipc_status_t ipc_queue_enqueue(ipc_queue_t *q, const uint8_t *bytes, uint32_t len,
                                   uint32_t txn_slot, uint32_t txn_gen);
ros_ipc_status_t ipc_queue_dequeue(ipc_queue_t *q, uint8_t *out_bytes, uint32_t out_cap,
                                   uint32_t *out_len, uint32_t *out_txn_slot, uint32_t *out_txn_gen);

/* ipc_message.c */
ros_ipc_status_t ipc_validate_message(const void *msg, size_t msg_size,
                                      bool expect_reply, const ros_ipc_header_t **out_hdr);
void ipc_copy_bytes(void *dst, const void *src, size_t len);

/* ipc_permission.c */
void ipc_perm_init(void);
ros_ipc_status_t ipc_handle_alloc(uint16_t ep_slot, uint64_t owner_tid, uint32_t rights,
                                  ros_ipc_handle_t *out_handle);
ipc_endpoint_t *ipc_perm_resolve(ros_ipc_handle_t handle, uint32_t required_rights,
                                 uint64_t caller_tid, uint16_t *out_ep_slot,
                                 ros_ipc_status_t *out_status);
void ipc_perm_revoke_endpoint(uint16_t ep_slot);
bool ipc_validate_user_buffer(const void *space_ptr, const void *addr,
                              size_t len, bool write_access);

/* ipc_endpoint.c */
ipc_endpoint_t *ipc_ep_get(uint16_t slot);
uint32_t ipc_next_request_id(void);
void ipc_ep_try_reclaim(ipc_endpoint_t *ep, uint16_t ep_slot);

/* ipc_timeout.c */
void ipc_wait_init(void);
int32_t ipc_wait_alloc(ipc_wait_kind_t kind, uint16_t ep_slot, uint16_t txn_slot,
                       uint32_t request_id, uint64_t deadline, thread_t *thread);
ipc_waiter_t *ipc_wait_get(int32_t slot);
bool ipc_wait_complete_one(int32_t slot, ipc_op_state_t target_state, ros_ipc_status_t status);
bool ipc_wait_wake_one_on_ep(uint16_t ep_slot, ipc_wait_kind_t kind, ros_ipc_status_t status);
void ipc_wait_close_endpoint(uint16_t ep_slot);
void ipc_wait_free(int32_t slot);
void ipc_wait_cleanup_tid(uint64_t tid);
void ipc_wait_check_deadlines(uint64_t now_tick);
int32_t ipc_wait_find_by_request(uint64_t owner_tid, uint32_t request_id);

/* ipc_request_reply.c */
void ipc_txn_init(void);
void ipc_txn_close_endpoint(uint16_t ep_slot);
void ipc_txn_cancel_for_tid(uint64_t tid);

#endif