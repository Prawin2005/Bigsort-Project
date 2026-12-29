#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"
#include "interrupt.h"
#include "scheduler.h"

static ipc_waiter_t g_waiters[ROS_IPC_MAX_WAITERS];

void ipc_wait_init(void)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        g_waiters[i].active = false;
        g_waiters[i].kind = IPC_WAIT_NONE;
        g_waiters[i].op_state = IPC_OP_FREE;
        g_waiters[i].ep_slot = 0U;
        g_waiters[i].txn_slot = 0U;
        g_waiters[i].request_id = 0U;
        g_waiters[i].deadline = 0ULL;
        g_waiters[i].thread = (thread_t *)0;
        g_waiters[i].result = ROS_IPC_OK;
    }
}

int32_t ipc_wait_alloc(ipc_wait_kind_t kind, uint16_t ep_slot, uint16_t txn_slot,
                       uint32_t request_id, uint64_t deadline, thread_t *thread)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (!g_waiters[i].active && g_waiters[i].op_state == IPC_OP_FREE) {
            g_waiters[i].active = true;
            g_waiters[i].kind = kind;
            g_waiters[i].op_state = IPC_OP_PENDING;
            g_waiters[i].ep_slot = ep_slot;
            g_waiters[i].txn_slot = txn_slot;
            g_waiters[i].request_id = request_id;
            g_waiters[i].deadline = deadline;
            g_waiters[i].thread = thread;
            g_waiters[i].result = ROS_IPC_WOULD_BLOCK;
            return (int32_t)i;
        }
    }
    return -1;
}

ipc_waiter_t *ipc_wait_get(int32_t slot)
{
    if (slot < 0 || slot >= (int32_t)ROS_IPC_MAX_WAITERS) {
        return (ipc_waiter_t *)0;
    }
    return &g_waiters[slot];
}

/*
 * Single-winner atomic completion (caller must hold irq_save_disable()).
 * Returns true iff this call transitioned the waiter from OP_PENDING.
 */
bool ipc_wait_complete_one(int32_t slot, ipc_op_state_t target_state, ros_ipc_status_t status)
{
    ipc_waiter_t *w = ipc_wait_get(slot);
    if (w == (ipc_waiter_t *)0 || !w->active || w->op_state != IPC_OP_PENDING) {
        return false;
    }

    w->op_state = target_state;
    w->result = status;
    w->active = false;

    if (target_state == IPC_OP_TIMED_OUT) {
        g_ipc_counters.timeout_count++;
    } else if (target_state == IPC_OP_CANCELLED) {
        g_ipc_counters.cancelled_count++;
    }

    if (w->thread != (thread_t *)0 && w->thread->in_use &&
        w->thread->state == THREAD_BLOCKED) {
        thread_wake_checked(w->thread);
    }
    return true;
}

bool ipc_wait_wake_one_on_ep(uint16_t ep_slot, ipc_wait_kind_t kind, ros_ipc_status_t status)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (g_waiters[i].active &&
            g_waiters[i].op_state == IPC_OP_PENDING &&
            g_waiters[i].ep_slot == ep_slot &&
            g_waiters[i].kind == kind) {
            return ipc_wait_complete_one((int32_t)i, IPC_OP_COMPLETED, status);
        }
    }
    return false;
}

void ipc_wait_close_endpoint(uint16_t ep_slot)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (g_waiters[i].active &&
            g_waiters[i].op_state == IPC_OP_PENDING &&
            g_waiters[i].ep_slot == ep_slot) {
            ipc_wait_complete_one((int32_t)i, IPC_OP_CLOSED, ROS_IPC_ENDPOINT_CLOSED);
        }
    }
}

void ipc_wait_free(int32_t slot)
{
    ipc_waiter_t *w = ipc_wait_get(slot);
    if (w == (ipc_waiter_t *)0) {
        return;
    }
    w->active = false;
    w->kind = IPC_WAIT_NONE;
    w->op_state = IPC_OP_FREE;
    w->ep_slot = 0U;
    w->txn_slot = 0U;
    w->request_id = 0U;
    w->deadline = 0ULL;
    w->thread = (thread_t *)0;
    w->result = ROS_IPC_OK;
}

int32_t ipc_wait_find_by_request(uint64_t owner_tid, uint32_t request_id)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (g_waiters[i].active &&
            g_waiters[i].op_state == IPC_OP_PENDING &&
            g_waiters[i].request_id == request_id &&
            g_waiters[i].thread != (thread_t *)0 &&
            (owner_tid == 0ULL || g_waiters[i].thread->id == owner_tid)) {
            return (int32_t)i;
        }
    }
    return -1;
}

void ipc_wait_cleanup_tid(uint64_t tid)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (g_waiters[i].active &&
            g_waiters[i].thread != (thread_t *)0 &&
            g_waiters[i].thread->id == tid) {
            ipc_wait_complete_one((int32_t)i, IPC_OP_CANCELLED, ROS_IPC_CANCELLED);
            ipc_wait_free((int32_t)i);
        }
    }
}

void ipc_wait_check_deadlines(uint64_t now_tick)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_WAITERS; i++) {
        if (g_waiters[i].active &&
            g_waiters[i].op_state == IPC_OP_PENDING &&
            g_waiters[i].deadline != ROS_IPC_WAIT_FOREVER &&
            g_waiters[i].deadline != ROS_IPC_NONBLOCKING &&
            now_tick >= g_waiters[i].deadline) {
            ipc_wait_complete_one((int32_t)i, IPC_OP_TIMED_OUT, ROS_IPC_TIMEOUT);
        }
    }
}

void ipc_check_timeouts(uint64_t now_tick)
{
    ipc_wait_check_deadlines(now_tick);
}

void ipc_cleanup_thread(uint64_t tid)
{
    uint64_t flags = irq_save_disable();
    ipc_wait_cleanup_tid(tid);
    ipc_txn_cancel_for_tid(tid);
    irq_restore(flags);
}

ros_ipc_status_t ros_ipc_cancel_wait(uint64_t owner_tid, uint32_t request_id)
{
    uint64_t flags = irq_save_disable();
    int32_t slot = ipc_wait_find_by_request(owner_tid, request_id);
    if (slot < 0) {
        irq_restore(flags);
        return ROS_IPC_INVALID_STATE;
    }
    bool ok = ipc_wait_complete_one(slot, IPC_OP_CANCELLED, ROS_IPC_CANCELLED);
    irq_restore(flags);
    return ok ? ROS_IPC_OK : ROS_IPC_INVALID_STATE;
}

ros_ipc_status_t ros_ipc_test_timeout_race(bool timeout_first)
{
    uint64_t flags = irq_save_disable();
    int32_t slot = ipc_wait_alloc(IPC_WAIT_RECV, 0xFFU, 0U, 9999U, 1ULL, (thread_t *)0);
    if (slot < 0) {
        irq_restore(flags);
        return ROS_IPC_NO_MEMORY;
    }

    bool first_won = false;
    bool second_won = false;

    if (timeout_first) {
        first_won = ipc_wait_complete_one(slot, IPC_OP_TIMED_OUT, ROS_IPC_TIMEOUT);
        second_won = ipc_wait_complete_one(slot, IPC_OP_COMPLETED, ROS_IPC_OK);
    } else {
        first_won = ipc_wait_complete_one(slot, IPC_OP_COMPLETED, ROS_IPC_OK);
        second_won = ipc_wait_complete_one(slot, IPC_OP_TIMED_OUT, ROS_IPC_TIMEOUT);
    }

    ipc_waiter_t *w = ipc_wait_get(slot);
    ros_ipc_status_t final_res = w->result;
    ipc_wait_free(slot);
    irq_restore(flags);

    if (!first_won || second_won) {
        return ROS_IPC_INVALID_STATE;
    }
    return final_res;
}