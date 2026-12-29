#ifndef ROS_IPC_H
#define ROS_IPC_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "ipc_config.h"
#include "ipc_status.h"
#include "ipc_types.h"

void ipc_init(void);
void ipc_check_timeouts(uint64_t now_tick);
void ipc_cleanup_thread(uint64_t tid);

/* Endpoint lifecycle & handle management */
ros_ipc_status_t ros_ipc_endpoint_create(uint32_t initial_rights, bool activate_now,
                                         ros_ipc_handle_t *out_handle, uint32_t *out_ep_id);
ros_ipc_status_t ros_ipc_endpoint_activate(ros_ipc_handle_t manage_handle);
ros_ipc_status_t ros_ipc_endpoint_close(ros_ipc_handle_t manage_handle);
ros_ipc_status_t ros_ipc_handle_derive(ros_ipc_handle_t parent_handle, uint32_t target_tid,
                                       uint32_t rights_mask, ros_ipc_handle_t *out_handle);
ros_ipc_status_t ros_ipc_handle_revoke(ros_ipc_handle_t manage_handle, ros_ipc_handle_t target);
ros_ipc_ep_state_t ros_ipc_endpoint_state(ros_ipc_handle_t handle);
uint32_t ros_ipc_endpoint_queue_count(ros_ipc_handle_t handle);
const ros_ipc_counters_t *ros_ipc_global_counters(void);

/* Bounded message send/receive (deadline = absolute CNTVCT_EL0 tick, 0=nonblock, ~0=forever). */
ros_ipc_status_t ros_ipc_send(ros_ipc_handle_t endpoint,
                              const void *message,
                              size_t message_size,
                              uint64_t deadline);

ros_ipc_status_t ros_ipc_receive(ros_ipc_handle_t endpoint,
                                 void *buffer,
                                 size_t buffer_size,
                                 size_t *received_size,
                                 uint64_t deadline);

/* Correlated request/reply with server reply token. */
ros_ipc_status_t ros_ipc_call(ros_ipc_handle_t endpoint,
                              const void *request,
                              size_t request_size,
                              void *reply_buf,
                              size_t reply_buf_size,
                              size_t *reply_received_size,
                              uint32_t *out_request_id,
                              uint64_t deadline);

ros_ipc_status_t ros_ipc_receive_request(ros_ipc_handle_t endpoint,
                                         void *buffer,
                                         size_t buffer_size,
                                         size_t *received_size,
                                         ros_ipc_reply_token_t *out_token,
                                         uint64_t deadline);

ros_ipc_status_t ros_ipc_reply(ros_ipc_reply_token_t token,
                               const void *response,
                               size_t response_size);

/* Cancellation & address-space buffer validation */
ros_ipc_status_t ros_ipc_cancel_request(uint32_t request_id);
ros_ipc_status_t ros_ipc_cancel_request_for_tid(uint64_t owner_tid, uint32_t request_id);
ros_ipc_status_t ros_ipc_cancel_wait(uint64_t owner_tid, uint32_t request_id);
bool ros_ipc_validate_buffer_for_space(const void *address_space, const void *addr,
                                       size_t len, bool write_access);

/* Deterministic race-check helper for IPC-20 (timeout vs message arrival). */
ros_ipc_status_t ros_ipc_test_timeout_race(bool timeout_first);

#endif