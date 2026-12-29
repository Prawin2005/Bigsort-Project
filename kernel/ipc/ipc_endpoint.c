#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"
#include "interrupt.h"
#include "scheduler.h"
#include "timer.h"

static ipc_endpoint_t g_endpoints[ROS_IPC_MAX_ENDPOINTS];
static uint32_t g_next_ep_id = 1U;
static uint32_t g_next_req_id = 1001U;
ros_ipc_counters_t g_ipc_counters;

void ipc_init(void)
{
    uint64_t flags = irq_save_disable();
    for (uint32_t i = 0U; i < ROS_IPC_MAX_ENDPOINTS; i++) {
        if (g_endpoints[i].in_use) {
            ipc_queue_destroy(&g_endpoints[i].queue);
        }
        g_endpoints[i].in_use = false;
        g_endpoints[i].endpoint_id = 0U;
        g_endpoints[i].owner_tid = 0ULL;
        g_endpoints[i].permissions = 0U;
        g_endpoints[i].ref_count = 0U;
        g_endpoints[i].state = IPC_EP_CLOSED;
    }
    g_next_ep_id = 1U;
    g_next_req_id = 1001U;
    g_ipc_counters.sent_count = 0ULL;
    g_ipc_counters.recv_count = 0ULL;
    g_ipc_counters.rejected_count = 0ULL;
    g_ipc_counters.timeout_count = 0ULL;
    g_ipc_counters.cancelled_count = 0ULL;
    g_ipc_counters.max_queue_depth = 0U;

    ipc_perm_init();
    ipc_wait_init();
    ipc_txn_init();
    irq_restore(flags);
}

ipc_endpoint_t *ipc_ep_get(uint16_t slot)
{
    if (slot >= ROS_IPC_MAX_ENDPOINTS) {
        return (ipc_endpoint_t *)0;
    }
    return &g_endpoints[slot];
}

uint32_t ipc_next_request_id(void)
{
    uint32_t id = g_next_req_id++;
    if (id == 0U) {
        id = g_next_req_id++;
    }
    return id;
}

void ipc_ep_try_reclaim(ipc_endpoint_t *ep, uint16_t ep_slot)
{
    if (ep != (ipc_endpoint_t *)0 && ep->in_use &&
        ep->state == IPC_EP_CLOSING && ep->ref_count == 0U) {
        ipc_queue_destroy(&ep->queue);
        ipc_perm_revoke_endpoint(ep_slot);
        ep->state = IPC_EP_CLOSED;
        ep->in_use = false;
        ep->endpoint_id = 0U;
        ep->permissions = 0U;
    }
}

const ros_ipc_counters_t *ros_ipc_global_counters(void)
{
    return &g_ipc_counters;
}

ros_ipc_status_t ros_ipc_endpoint_create(uint32_t initial_rights, bool activate_now,
                                         ros_ipc_handle_t *out_handle, uint32_t *out_ep_id)
{
    if (out_handle == (ros_ipc_handle_t *)0) {
        return ROS_IPC_INVALID_STATE;
    }
    if ((initial_rights & ~IPC_RIGHT_ALL) != 0U) {
        return ROS_IPC_PERMISSION_DENIED;
    }

    uint64_t flags = irq_save_disable();
    for (uint32_t i = 0U; i < ROS_IPC_MAX_ENDPOINTS; i++) {
        if (!g_endpoints[i].in_use) {
            ipc_endpoint_t *ep = &g_endpoints[i];
            ros_ipc_status_t qst = ipc_queue_init(&ep->queue);
            if (qst != ROS_IPC_OK) {
                irq_restore(flags);
                return qst;
            }

            thread_t *cur = scheduler_current();
            ep->in_use = true;
            ep->endpoint_id = g_next_ep_id++;
            ep->owner_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
            ep->permissions = initial_rights;
            ep->ref_count = 0U;
            ep->state = activate_now ? IPC_EP_ACTIVE : IPC_EP_CREATED;

            ros_ipc_status_t hst = ipc_handle_alloc((uint16_t)i, 0ULL, initial_rights, out_handle);
            if (hst != ROS_IPC_OK) {
                ipc_queue_destroy(&ep->queue);
                ep->in_use = false;
                ep->state = IPC_EP_CLOSED;
                irq_restore(flags);
                return hst;
            }

            if (out_ep_id != (uint32_t *)0) {
                *out_ep_id = ep->endpoint_id;
            }
            irq_restore(flags);
            return ROS_IPC_OK;
        }
    }

    irq_restore(flags);
    return ROS_IPC_NO_MEMORY;
}

ros_ipc_status_t ros_ipc_endpoint_activate(ros_ipc_handle_t manage_handle)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;

    ipc_endpoint_t *ep = ipc_perm_resolve(manage_handle, IPC_RIGHT_MANAGE, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }
    if (ep->state != IPC_EP_CREATED) {
        irq_restore(flags);
        return ROS_IPC_INVALID_STATE;
    }

    ep->state = IPC_EP_ACTIVE;
    irq_restore(flags);
    return ROS_IPC_OK;
}

ros_ipc_status_t ros_ipc_endpoint_close(ros_ipc_handle_t manage_handle)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;

    ipc_endpoint_t *ep = ipc_perm_resolve(manage_handle, IPC_RIGHT_MANAGE, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }
    if (ep->state == IPC_EP_CLOSING || ep->state == IPC_EP_CLOSED) {
        irq_restore(flags);
        return ROS_IPC_ENDPOINT_CLOSED;
    }

    ep->state = IPC_EP_CLOSING;
    ipc_wait_close_endpoint(ep_slot);
    ipc_txn_close_endpoint(ep_slot);
    ipc_ep_try_reclaim(ep, ep_slot);
    irq_restore(flags);
    return ROS_IPC_OK;
}

ros_ipc_ep_state_t ros_ipc_endpoint_state(ros_ipc_handle_t handle)
{
    uint64_t flags = irq_save_disable();
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;

    ipc_endpoint_t *ep = ipc_perm_resolve(handle, 0U, caller_tid, &ep_slot, &st);
    ros_ipc_ep_state_t state = (ep != (ipc_endpoint_t *)0) ? ep->state : IPC_EP_CLOSED;
    irq_restore(flags);
    return state;
}

uint32_t ros_ipc_endpoint_queue_count(ros_ipc_handle_t handle)
{
    uint64_t flags = irq_save_disable();
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;

    ipc_endpoint_t *ep = ipc_perm_resolve(handle, 0U, caller_tid, &ep_slot, &st);
    uint32_t count = (ep != (ipc_endpoint_t *)0) ? ipc_queue_count(&ep->queue) : 0U;
    irq_restore(flags);
    return count;
}

ros_ipc_status_t ipc_send_internal(ros_ipc_handle_t endpoint,
                                   const void *message,
                                   size_t message_size,
                                   uint32_t txn_slot,
                                   uint32_t txn_gen,
                                   uint64_t deadline)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    const void *space = (cur != (thread_t *)0) ? cur->address_space : (const void *)0;

    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;
    ipc_endpoint_t *ep = ipc_perm_resolve(endpoint, IPC_RIGHT_SEND, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }

    if (ep->state != IPC_EP_ACTIVE) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return (ep->state == IPC_EP_CREATED) ? ROS_IPC_INVALID_STATE : ROS_IPC_ENDPOINT_CLOSED;
    }

    if (!ipc_validate_user_buffer(space, message, message_size, false)) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_MESSAGE;
    }

    const ros_ipc_header_t *hdr = (const ros_ipc_header_t *)0;
    st = ipc_validate_message(message, message_size, false, &hdr);
    if (st != ROS_IPC_OK) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }

    while (ipc_queue_is_full(&ep->queue)) {
        if (deadline == ROS_IPC_NONBLOCKING) {
            irq_restore(flags);
            return ROS_IPC_QUEUE_FULL;
        }
        uint64_t now = timer_read_counter();
        if (deadline != ROS_IPC_WAIT_FOREVER && now >= deadline) {
            g_ipc_counters.timeout_count++;
            irq_restore(flags);
            return ROS_IPC_TIMEOUT;
        }
        if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle) {
            irq_restore(flags);
            return ROS_IPC_QUEUE_FULL;
        }

        int32_t wslot = ipc_wait_alloc(IPC_WAIT_SEND, ep_slot, (uint16_t)txn_slot,
                                       hdr->request_id, deadline, cur);
        if (wslot < 0) {
            irq_restore(flags);
            return ROS_IPC_NO_MEMORY;
        }

        ep->ref_count++;
        cur->state = THREAD_BLOCKED;
        scheduler_remove(cur);

        scheduler_schedule();

        /* Resumed after wake/timeout/cancel/close (IRQs remain masked). */
        ipc_waiter_t *w = ipc_wait_get(wslot);
        ipc_op_state_t wstate = w->op_state;
        ros_ipc_status_t wres = w->result;
        ipc_wait_free(wslot);

        ep->ref_count--;
        if (ep->state != IPC_EP_ACTIVE) {
            ipc_ep_try_reclaim(ep, ep_slot);
            irq_restore(flags);
            return ROS_IPC_ENDPOINT_CLOSED;
        }
        if (wstate != IPC_OP_COMPLETED) {
            irq_restore(flags);
            return wres;
        }
    }

    st = ipc_queue_enqueue(&ep->queue, (const uint8_t *)message, (uint32_t)message_size, txn_slot, txn_gen);
    if (st == ROS_IPC_OK) {
        g_ipc_counters.sent_count++;
        ipc_wait_wake_one_on_ep(ep_slot, IPC_WAIT_RECV, ROS_IPC_OK);
    }
    irq_restore(flags);
    return st;
}

ros_ipc_status_t ros_ipc_send(ros_ipc_handle_t endpoint,
                              const void *message,
                              size_t message_size,
                              uint64_t deadline)
{
    return ipc_send_internal(endpoint, message, message_size, 0xFFFFU, 0U, deadline);
}

ros_ipc_status_t ipc_receive_internal(ros_ipc_handle_t endpoint,
                                      void *buffer,
                                      size_t buffer_size,
                                      size_t *received_size,
                                      uint32_t *out_txn_slot,
                                      uint32_t *out_txn_gen,
                                      uint64_t deadline)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    const void *space = (cur != (thread_t *)0) ? cur->address_space : (const void *)0;

    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;
    ipc_endpoint_t *ep = ipc_perm_resolve(endpoint, IPC_RIGHT_RECEIVE, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }

    if (ep->state != IPC_EP_ACTIVE) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return (ep->state == IPC_EP_CREATED) ? ROS_IPC_INVALID_STATE : ROS_IPC_ENDPOINT_CLOSED;
    }

    if (!ipc_validate_user_buffer(space, buffer, buffer_size, true)) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_MESSAGE;
    }

    while (ipc_queue_is_empty(&ep->queue)) {
        if (deadline == ROS_IPC_NONBLOCKING) {
            irq_restore(flags);
            return ROS_IPC_WOULD_BLOCK;
        }
        uint64_t now = timer_read_counter();
        if (deadline != ROS_IPC_WAIT_FOREVER && now >= deadline) {
            g_ipc_counters.timeout_count++;
            irq_restore(flags);
            return ROS_IPC_TIMEOUT;
        }
        if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle) {
            irq_restore(flags);
            return ROS_IPC_WOULD_BLOCK;
        }

        int32_t wslot = ipc_wait_alloc(IPC_WAIT_RECV, ep_slot, 0U, 0U, deadline, cur);
        if (wslot < 0) {
            irq_restore(flags);
            return ROS_IPC_NO_MEMORY;
        }

        ep->ref_count++;
        cur->state = THREAD_BLOCKED;
        scheduler_remove(cur);

        scheduler_schedule();

        ipc_waiter_t *w = ipc_wait_get(wslot);
        ipc_op_state_t wstate = w->op_state;
        ros_ipc_status_t wres = w->result;
        ipc_wait_free(wslot);

        ep->ref_count--;
        if (ep->state != IPC_EP_ACTIVE) {
            ipc_ep_try_reclaim(ep, ep_slot);
            irq_restore(flags);
            return ROS_IPC_ENDPOINT_CLOSED;
        }
        if (wstate != IPC_OP_COMPLETED) {
            irq_restore(flags);
            return wres;
        }
    }

    uint32_t out_len = 0U;
    st = ipc_queue_dequeue(&ep->queue, (uint8_t *)buffer, (uint32_t)buffer_size,
                           &out_len, out_txn_slot, out_txn_gen);
    if (st == ROS_IPC_OK) {
        if (received_size != (size_t *)0) {
            *received_size = (size_t)out_len;
        }
        g_ipc_counters.recv_count++;
        ipc_wait_wake_one_on_ep(ep_slot, IPC_WAIT_SEND, ROS_IPC_OK);
    }
    irq_restore(flags);
    return st;
}

ros_ipc_status_t ros_ipc_receive(ros_ipc_handle_t endpoint,
                                 void *buffer,
                                 size_t buffer_size,
                                 size_t *received_size,
                                 uint64_t deadline)
{
    return ipc_receive_internal(endpoint, buffer, buffer_size, received_size,
                                (uint32_t *)0, (uint32_t *)0, deadline);
}