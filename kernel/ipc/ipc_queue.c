#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"
#include "page_allocator.h"

void ipc_copy_bytes(void *dst, const void *src, size_t len)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0U; i < len; i++) {
        d[i] = s[i];
    }
}

static ipc_msg_slot_t *queue_slot_ptr(const ipc_queue_t *q, uint32_t idx)
{
    uint32_t page_idx = idx / ROS_IPC_SLOTS_PER_PAGE;
    uint32_t slot_off = idx % ROS_IPC_SLOTS_PER_PAGE;
    uint64_t pa = q->pages[page_idx];
    if (pa == 0ULL) {
        return (ipc_msg_slot_t *)0;
    }
    ipc_msg_slot_t *base = (ipc_msg_slot_t *)(uintptr_t)pa;
    return &base[slot_off];
}

ros_ipc_status_t ipc_queue_init(ipc_queue_t *q)
{
    if (q == (ipc_queue_t *)0) {
        return ROS_IPC_INVALID_STATE;
    }
    for (uint32_t i = 0U; i < ROS_IPC_QUEUE_PAGES; i++) {
        q->pages[i] = 0ULL;
    }
    q->head = 0U;
    q->tail = 0U;
    q->count = 0U;
    q->max_depth = 0U;

    for (uint32_t i = 0U; i < ROS_IPC_QUEUE_PAGES; i++) {
        uint64_t pa = page_alloc();
        if (pa == 0ULL) {
            ipc_queue_destroy(q);
            return ROS_IPC_NO_MEMORY;
        }
        uint64_t *p = (uint64_t *)(uintptr_t)pa;
        for (uint32_t w = 0U; w < (4096U / 8U); w++) {
            p[w] = 0ULL;
        }
        q->pages[i] = pa;
    }
    return ROS_IPC_OK;
}

void ipc_queue_destroy(ipc_queue_t *q)
{
    if (q == (ipc_queue_t *)0) {
        return;
    }
    for (uint32_t i = 0U; i < ROS_IPC_QUEUE_PAGES; i++) {
        if (q->pages[i] != 0ULL) {
            page_free(q->pages[i]);
            q->pages[i] = 0ULL;
        }
    }
    q->head = 0U;
    q->tail = 0U;
    q->count = 0U;
}

bool ipc_queue_is_empty(const ipc_queue_t *q)
{
    return (q == (const ipc_queue_t *)0) || (q->count == 0U);
}

bool ipc_queue_is_full(const ipc_queue_t *q)
{
    return (q == (const ipc_queue_t *)0) || (q->count >= ROS_IPC_QUEUE_CAPACITY);
}

uint32_t ipc_queue_count(const ipc_queue_t *q)
{
    return (q == (const ipc_queue_t *)0) ? 0U : q->count;
}

ros_ipc_status_t ipc_queue_enqueue(ipc_queue_t *q, const uint8_t *bytes, uint32_t len,
                                   uint32_t txn_slot, uint32_t txn_gen)
{
    if (q == (ipc_queue_t *)0 || bytes == (const uint8_t *)0) {
        return ROS_IPC_INVALID_MESSAGE;
    }
    if (len > (uint32_t)(sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD)) {
        return ROS_IPC_MESSAGE_TOO_LARGE;
    }
    if (ipc_queue_is_full(q)) {
        return ROS_IPC_QUEUE_FULL;
    }

    ipc_msg_slot_t *slot = queue_slot_ptr(q, q->tail);
    if (slot == (ipc_msg_slot_t *)0) {
        return ROS_IPC_NO_MEMORY;
    }

    slot->total_len = len;
    slot->txn_slot = txn_slot;
    slot->txn_gen = txn_gen;
    slot->reserved = 0U;
    ipc_copy_bytes(slot->data, bytes, (size_t)len);

    q->tail = (q->tail + 1U) % ROS_IPC_QUEUE_CAPACITY;
    q->count++;
    if (q->count > q->max_depth) {
        q->max_depth = q->count;
    }
    if (q->count > g_ipc_counters.max_queue_depth) {
        g_ipc_counters.max_queue_depth = q->count;
    }
    return ROS_IPC_OK;
}

ros_ipc_status_t ipc_queue_dequeue(ipc_queue_t *q, uint8_t *out_bytes, uint32_t out_cap,
                                   uint32_t *out_len, uint32_t *out_txn_slot, uint32_t *out_txn_gen)
{
    if (q == (ipc_queue_t *)0 || ipc_queue_is_empty(q)) {
        return ROS_IPC_WOULD_BLOCK;
    }

    ipc_msg_slot_t *slot = queue_slot_ptr(q, q->head);
    if (slot == (ipc_msg_slot_t *)0) {
        return ROS_IPC_INVALID_STATE;
    }
    if (slot->total_len > out_cap) {
        return ROS_IPC_MESSAGE_TOO_LARGE;
    }

    ipc_copy_bytes(out_bytes, slot->data, (size_t)slot->total_len);
    if (out_len != (uint32_t *)0) {
        *out_len = slot->total_len;
    }
    if (out_txn_slot != (uint32_t *)0) {
        *out_txn_slot = slot->txn_slot;
    }
    if (out_txn_gen != (uint32_t *)0) {
        *out_txn_gen = slot->txn_gen;
    }

    slot->total_len = 0U;
    slot->txn_slot = 0U;
    slot->txn_gen = 0U;
    q->head = (q->head + 1U) % ROS_IPC_QUEUE_CAPACITY;
    q->count--;
    return ROS_IPC_OK;
}