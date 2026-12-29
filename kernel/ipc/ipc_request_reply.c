#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"
#include "interrupt.h"
#include "scheduler.h"
#include "timer.h"

extern ros_ipc_status_t ipc_send_internal(ros_ipc_handle_t endpoint,
                                          const void *message,
                                          size_t message_size,
                                          uint32_t txn_slot,
                                          uint32_t txn_gen,
                                          uint64_t deadline);

extern ros_ipc_status_t ipc_receive_internal(ros_ipc_handle_t endpoint,
                                             void *buffer,
                                             size_t buffer_size,
                                             size_t *received_size,
                                             uint32_t *out_txn_slot,
                                             uint32_t *out_txn_gen,
                                             uint64_t deadline);

static ipc_txn_t g_txns[ROS_IPC_MAX_TXNS];
static uint16_t g_next_txn_gen = 1U;

void ipc_txn_init(void)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_TXNS; i++) {
        g_txns[i].in_use = false;
        g_txns[i].generation = 0U;
        g_txns[i].ep_slot = 0U;
        g_txns[i].request_id = 0U;
        g_txns[i].client_tid = 0ULL;
        g_txns[i].deadline = 0ULL;
        g_txns[i].state = IPC_OP_FREE;
        g_txns[i].reply_len = 0U;
        g_txns[i].waiter_slot = -1;
    }
    g_next_txn_gen = 1U;
}

static void txn_free_slot(uint32_t slot)
{
    if (slot >= ROS_IPC_MAX_TXNS) {
        return;
    }
    g_txns[slot].in_use = false;
    g_txns[slot].state = IPC_OP_FREE;
    g_txns[slot].reply_len = 0U;
    g_txns[slot].waiter_slot = -1;
}

void ipc_txn_close_endpoint(uint16_t ep_slot)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_TXNS; i++) {
        if (g_txns[i].in_use && g_txns[i].ep_slot == ep_slot && g_txns[i].state == IPC_OP_PENDING) {
            g_txns[i].state = IPC_OP_CLOSED;
            if (g_txns[i].waiter_slot >= 0) {
                ipc_wait_complete_one(g_txns[i].waiter_slot, IPC_OP_CLOSED, ROS_IPC_ENDPOINT_CLOSED);
            }
        }
    }
}

void ipc_txn_cancel_for_tid(uint64_t tid)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_TXNS; i++) {
        if (g_txns[i].in_use && g_txns[i].client_tid == tid && g_txns[i].state == IPC_OP_PENDING) {
            g_txns[i].state = IPC_OP_CANCELLED;
            if (g_txns[i].waiter_slot >= 0) {
                ipc_wait_complete_one(g_txns[i].waiter_slot, IPC_OP_CANCELLED, ROS_IPC_CANCELLED);
            }
        }
    }
}

ros_ipc_status_t ros_ipc_cancel_request_for_tid(uint64_t owner_tid, uint32_t request_id)
{
    uint64_t flags = irq_save_disable();
    for (uint32_t i = 0U; i < ROS_IPC_MAX_TXNS; i++) {
        if (g_txns[i].in_use && g_txns[i].request_id == request_id) {
            if (owner_tid != 0ULL && g_txns[i].client_tid != owner_tid) {
                g_ipc_counters.rejected_count++;
                irq_restore(flags);
                return ROS_IPC_PERMISSION_DENIED;
            }
            if (g_txns[i].state != IPC_OP_PENDING) {
                irq_restore(flags);
                return ROS_IPC_INVALID_STATE;
            }
            g_txns[i].state = IPC_OP_CANCELLED;
            if (g_txns[i].waiter_slot >= 0) {
                ipc_wait_complete_one(g_txns[i].waiter_slot, IPC_OP_CANCELLED, ROS_IPC_CANCELLED);
            }
            irq_restore(flags);
            return ROS_IPC_OK;
        }
    }
    irq_restore(flags);
    return ROS_IPC_INVALID_STATE;
}

ros_ipc_status_t ros_ipc_cancel_request(uint32_t request_id)
{
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    return ros_ipc_cancel_request_for_tid(caller_tid, request_id);
}

ros_ipc_status_t ros_ipc_call(ros_ipc_handle_t endpoint,
                              const void *request,
                              size_t request_size,
                              void *reply_buf,
                              size_t reply_buf_size,
                              size_t *reply_received_size,
                              uint32_t *out_request_id,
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
        return ROS_IPC_ENDPOINT_CLOSED;
    }
    if (!ipc_validate_user_buffer(space, request, request_size, false) ||
        !ipc_validate_user_buffer(space, reply_buf, reply_buf_size, true)) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_MESSAGE;
    }

    const ros_ipc_header_t *req_hdr = (const ros_ipc_header_t *)0;
    st = ipc_validate_message(request, request_size, false, &req_hdr);
    if (st != ROS_IPC_OK) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }

    if (deadline != ROS_IPC_WAIT_FOREVER && deadline != ROS_IPC_NONBLOCKING &&
        timer_read_counter() >= deadline) {
        g_ipc_counters.timeout_count++;
        irq_restore(flags);
        return ROS_IPC_TIMEOUT;
    }

    /* Allocate transaction record before sending request. */
    uint32_t tslot = ROS_IPC_MAX_TXNS;
    for (uint32_t i = 0U; i < ROS_IPC_MAX_TXNS; i++) {
        if (!g_txns[i].in_use) {
            tslot = i;
            break;
        }
    }
    if (tslot >= ROS_IPC_MAX_TXNS) {
        irq_restore(flags);
        return ROS_IPC_NO_MEMORY;
    }

    uint16_t tgen = g_next_txn_gen++;
    if (tgen == 0U) {
        tgen = g_next_txn_gen++;
    }
    uint32_t req_id = (req_hdr->request_id != 0U) ? req_hdr->request_id : ipc_next_request_id();
    if (out_request_id != (uint32_t *)0) {
        *out_request_id = req_id;
    }

    /* Copy request locally so request_id is guaranteed populated and immutable. */
    uint8_t local_req[sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD];
    ipc_copy_bytes(local_req, request, request_size);
    ((ros_ipc_header_t *)local_req)->request_id = req_id;

    g_txns[tslot].in_use = true;
    g_txns[tslot].generation = tgen;
    g_txns[tslot].ep_slot = ep_slot;
    g_txns[tslot].request_id = req_id;
    g_txns[tslot].client_tid = caller_tid;
    g_txns[tslot].deadline = deadline;
    g_txns[tslot].state = IPC_OP_PENDING;
    g_txns[tslot].reply_len = 0U;
    g_txns[tslot].waiter_slot = -1;

    irq_restore(flags);

    st = ipc_send_internal(endpoint, local_req, request_size, tslot, (uint32_t)tgen, deadline);
    flags = irq_save_disable();
    if (st != ROS_IPC_OK) {
        txn_free_slot(tslot);
        irq_restore(flags);
        return st;
    }

    /* Wait for correlated reply unless server already replied before we blocked. */
    if (g_txns[tslot].state == IPC_OP_PENDING) {
        if (deadline == ROS_IPC_NONBLOCKING) {
            g_txns[tslot].state = IPC_OP_CANCELLED;
            txn_free_slot(tslot);
            irq_restore(flags);
            return ROS_IPC_WOULD_BLOCK;
        }
        if (cur == (thread_t *)0 || cur->is_bootstrap || cur->is_idle) {
            g_txns[tslot].state = IPC_OP_CANCELLED;
            txn_free_slot(tslot);
            irq_restore(flags);
            return ROS_IPC_WOULD_BLOCK;
        }

        int32_t wslot = ipc_wait_alloc(IPC_WAIT_REPLY, ep_slot, (uint16_t)tslot,
                                       req_id, deadline, cur);
        if (wslot < 0) {
            g_txns[tslot].state = IPC_OP_CANCELLED;
            txn_free_slot(tslot);
            irq_restore(flags);
            return ROS_IPC_NO_MEMORY;
        }
        g_txns[tslot].waiter_slot = wslot;
        ep->ref_count++;
        cur->state = THREAD_BLOCKED;
        scheduler_remove(cur);

        scheduler_schedule();

        ipc_waiter_t *w = ipc_wait_get(wslot);
        ipc_op_state_t wstate = w->op_state;
        ros_ipc_status_t wres = w->result;
        ipc_wait_free(wslot);
        g_txns[tslot].waiter_slot = -1;

        ep->ref_count--;
        if (wstate != IPC_OP_COMPLETED) {
            g_txns[tslot].state = wstate;
            txn_free_slot(tslot);
            ipc_ep_try_reclaim(ep, ep_slot);
            irq_restore(flags);
            return wres;
        }
    }

    /* Validate completed reply copy bounds before copying to client. */
    ros_ipc_status_t ret = ROS_IPC_OK;
    if (g_txns[tslot].state != IPC_OP_COMPLETED) {
        ret = (g_txns[tslot].state == IPC_OP_TIMED_OUT) ? ROS_IPC_TIMEOUT :
              (g_txns[tslot].state == IPC_OP_CLOSED)    ? ROS_IPC_ENDPOINT_CLOSED :
                                                          ROS_IPC_CANCELLED;
    } else if (g_txns[tslot].reply_len > (uint32_t)reply_buf_size) {
        ret = ROS_IPC_MESSAGE_TOO_LARGE;
    } else {
        ipc_copy_bytes(reply_buf, g_txns[tslot].reply_data, (size_t)g_txns[tslot].reply_len);
        if (reply_received_size != (size_t *)0) {
            *reply_received_size = (size_t)g_txns[tslot].reply_len;
        }
    }

    txn_free_slot(tslot);
    irq_restore(flags);
    return ret;
}

ros_ipc_status_t ros_ipc_receive_request(ros_ipc_handle_t endpoint,
                                         void *buffer,
                                         size_t buffer_size,
                                         size_t *received_size,
                                         ros_ipc_reply_token_t *out_token,
                                         uint64_t deadline)
{
    uint32_t txn_slot = 0xFFFFU;
    uint32_t txn_gen = 0U;
    ros_ipc_status_t st = ipc_receive_internal(endpoint, buffer, buffer_size,
                                               received_size, &txn_slot, &txn_gen, deadline);
    if (st == ROS_IPC_OK && out_token != (ros_ipc_reply_token_t *)0) {
        const ros_ipc_header_t *hdr = (const ros_ipc_header_t *)buffer;
        uint64_t client_tid = 0ULL;
        uint64_t flags = irq_save_disable();
        if (txn_slot < ROS_IPC_MAX_TXNS && g_txns[txn_slot].in_use &&
            g_txns[txn_slot].generation == (uint16_t)txn_gen) {
            client_tid = g_txns[txn_slot].client_tid;
        }
        irq_restore(flags);

        out_token->txn_slot = (uint16_t)txn_slot;
        out_token->txn_gen = (uint16_t)txn_gen;
        out_token->request_id = hdr->request_id;
        out_token->client_tid = client_tid;
    }
    return st;
}

ros_ipc_status_t ros_ipc_reply(ros_ipc_reply_token_t token,
                               const void *response,
                               size_t response_size)
{
    uint64_t flags = irq_save_disable();
    thread_t *cur = scheduler_current();
    const void *space = (cur != (thread_t *)0) ? cur->address_space : (const void *)0;

    if (token.txn_slot >= ROS_IPC_MAX_TXNS || token.txn_gen == 0U) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_HANDLE;
    }

    ipc_txn_t *txn = &g_txns[token.txn_slot];
    if (!txn->in_use || txn->generation != token.txn_gen || txn->client_tid != token.client_tid) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_HANDLE;
    }

    /* Late reply after timeout, cancel, close, or prior completion is rejected safely. */
    if (txn->state != IPC_OP_PENDING) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return (txn->state == IPC_OP_TIMED_OUT) ? ROS_IPC_TIMEOUT :
               (txn->state == IPC_OP_CANCELLED) ? ROS_IPC_CANCELLED :
               (txn->state == IPC_OP_CLOSED)    ? ROS_IPC_ENDPOINT_CLOSED :
                                                  ROS_IPC_INVALID_STATE;
    }

    if (!ipc_validate_user_buffer(space, response, response_size, false)) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_MESSAGE;
    }

    const ros_ipc_header_t *hdr = (const ros_ipc_header_t *)0;
    ros_ipc_status_t st = ipc_validate_message(response, response_size, true, &hdr);
    if (st != ROS_IPC_OK) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return st;
    }

    /* Enforce exact request_id correlation. */
    if (hdr->request_id != txn->request_id || hdr->request_id != token.request_id) {
        g_ipc_counters.rejected_count++;
        irq_restore(flags);
        return ROS_IPC_INVALID_MESSAGE;
    }

    /* Atomic check against expiry right before completing transaction. */
    if (txn->deadline != ROS_IPC_WAIT_FOREVER && txn->deadline != ROS_IPC_NONBLOCKING &&
        timer_read_counter() >= txn->deadline) {
        txn->state = IPC_OP_TIMED_OUT;
        if (txn->waiter_slot >= 0) {
            ipc_wait_complete_one(txn->waiter_slot, IPC_OP_TIMED_OUT, ROS_IPC_TIMEOUT);
        }
        irq_restore(flags);
        return ROS_IPC_TIMEOUT;
    }

    ipc_copy_bytes(txn->reply_data, response, response_size);
    txn->reply_len = (uint32_t)response_size;
    txn->state = IPC_OP_COMPLETED;
    g_ipc_counters.sent_count++;

    if (txn->waiter_slot >= 0) {
        ipc_wait_complete_one(txn->waiter_slot, IPC_OP_COMPLETED, ROS_IPC_OK);
    }

    irq_restore(flags);
    return ROS_IPC_OK;
}