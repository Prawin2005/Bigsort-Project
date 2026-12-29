#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"
#include "memory_types.h"
#include "page_table.h"
#include "paging.h"
#include "address_space.h"
#include "scheduler.h"

static ipc_handle_entry_t g_handles[ROS_IPC_MAX_HANDLES];
static uint16_t g_next_gen = 1U;

void ipc_perm_init(void)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_HANDLES; i++) {
        g_handles[i].in_use = false;
        g_handles[i].generation = 0U;
        g_handles[i].ep_slot = 0U;
        g_handles[i].owner_tid = 0ULL;
        g_handles[i].rights = 0U;
    }
    g_next_gen = 1U;
}

ros_ipc_status_t ipc_handle_alloc(uint16_t ep_slot, uint64_t owner_tid, uint32_t rights,
                                  ros_ipc_handle_t *out_handle)
{
    if (out_handle == (ros_ipc_handle_t *)0) {
        return ROS_IPC_INVALID_STATE;
    }
    if ((rights & ~IPC_RIGHT_ALL) != 0U) {
        return ROS_IPC_PERMISSION_DENIED;
    }

    for (uint32_t i = 0U; i < ROS_IPC_MAX_HANDLES; i++) {
        if (!g_handles[i].in_use) {
            uint16_t gen = g_next_gen++;
            if (gen == 0U) {
                gen = g_next_gen++;
            }
            g_handles[i].in_use = true;
            g_handles[i].generation = gen;
            g_handles[i].ep_slot = ep_slot;
            g_handles[i].owner_tid = owner_tid;
            g_handles[i].rights = rights;

            out_handle->slot = (uint16_t)i;
            out_handle->generation = gen;
            out_handle->rights = rights;
            return ROS_IPC_OK;
        }
    }
    return ROS_IPC_NO_MEMORY;
}

ipc_endpoint_t *ipc_perm_resolve(ros_ipc_handle_t handle, uint32_t required_rights,
                                 uint64_t caller_tid, uint16_t *out_ep_slot,
                                 ros_ipc_status_t *out_status)
{
    if (handle.slot >= ROS_IPC_MAX_HANDLES || handle.generation == 0U) {
        if (out_status != (ros_ipc_status_t *)0) {
            *out_status = ROS_IPC_INVALID_HANDLE;
        }
        return (ipc_endpoint_t *)0;
    }

    ipc_handle_entry_t *he = &g_handles[handle.slot];
    if (!he->in_use || he->generation != handle.generation) {
        if (out_status != (ros_ipc_status_t *)0) {
            *out_status = ROS_IPC_INVALID_HANDLE;
        }
        return (ipc_endpoint_t *)0;
    }

    /* Check handle ownership (0 means explicitly shared kernel handle). */
    if (he->owner_tid != 0ULL && he->owner_tid != caller_tid) {
        if (out_status != (ros_ipc_status_t *)0) {
            *out_status = ROS_IPC_PERMISSION_DENIED;
        }
        return (ipc_endpoint_t *)0;
    }

    /* Kernel-side rights check (never trust caller-supplied handle.rights field alone). */
    if ((he->rights & required_rights) != required_rights) {
        if (out_status != (ros_ipc_status_t *)0) {
            *out_status = ROS_IPC_PERMISSION_DENIED;
        }
        return (ipc_endpoint_t *)0;
    }

    ipc_endpoint_t *ep = ipc_ep_get(he->ep_slot);
    if (ep == (ipc_endpoint_t *)0 || !ep->in_use) {
        if (out_status != (ros_ipc_status_t *)0) {
            *out_status = ROS_IPC_ENDPOINT_CLOSED;
        }
        return (ipc_endpoint_t *)0;
    }

    if (out_ep_slot != (uint16_t *)0) {
        *out_ep_slot = he->ep_slot;
    }
    if (out_status != (ros_ipc_status_t *)0) {
        *out_status = ROS_IPC_OK;
    }
    return ep;
}

void ipc_perm_revoke_endpoint(uint16_t ep_slot)
{
    for (uint32_t i = 0U; i < ROS_IPC_MAX_HANDLES; i++) {
        if (g_handles[i].in_use && g_handles[i].ep_slot == ep_slot) {
            g_handles[i].in_use = false;
            g_handles[i].rights = 0U;
            g_handles[i].owner_tid = 0ULL;
        }
    }
}

ros_ipc_status_t ros_ipc_handle_derive(ros_ipc_handle_t parent_handle, uint32_t target_tid,
                                       uint32_t rights_mask, ros_ipc_handle_t *out_handle)
{
    if (out_handle == (ros_ipc_handle_t *)0) {
        return ROS_IPC_INVALID_STATE;
    }
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;

    ipc_endpoint_t *ep = ipc_perm_resolve(parent_handle, IPC_RIGHT_MANAGE, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        return st;
    }
    if (ep->state != IPC_EP_ACTIVE && ep->state != IPC_EP_CREATED) {
        return ROS_IPC_ENDPOINT_CLOSED;
    }

    /* Cannot grant rights outside parent handle / endpoint permissions. */
    ipc_handle_entry_t *parent_entry = &g_handles[parent_handle.slot];
    if ((rights_mask & ~parent_entry->rights) != 0U ||
        (rights_mask & ~ep->permissions) != 0U) {
        g_ipc_counters.rejected_count++;
        return ROS_IPC_PERMISSION_DENIED;
    }

    return ipc_handle_alloc(ep_slot, (uint64_t)target_tid, rights_mask, out_handle);
}

ros_ipc_status_t ros_ipc_handle_revoke(ros_ipc_handle_t manage_handle, ros_ipc_handle_t target)
{
    thread_t *cur = scheduler_current();
    uint64_t caller_tid = (cur != (thread_t *)0) ? cur->id : 0ULL;
    uint16_t ep_slot = 0U;
    ros_ipc_status_t st = ROS_IPC_OK;

    ipc_endpoint_t *ep = ipc_perm_resolve(manage_handle, IPC_RIGHT_MANAGE, caller_tid, &ep_slot, &st);
    if (ep == (ipc_endpoint_t *)0) {
        g_ipc_counters.rejected_count++;
        return st;
    }

    if (target.slot >= ROS_IPC_MAX_HANDLES || !g_handles[target.slot].in_use ||
        g_handles[target.slot].generation != target.generation ||
        g_handles[target.slot].ep_slot != ep_slot) {
        return ROS_IPC_INVALID_HANDLE;
    }

    g_handles[target.slot].in_use = false;
    g_handles[target.slot].rights = 0U;
    g_handles[target.slot].owner_tid = 0ULL;
    return ROS_IPC_OK;
}

bool ipc_validate_user_buffer(const void *space_ptr, const void *addr,
                              size_t len, bool write_access)
{
    if (addr == (const void *)0 || len == 0U) {
        return false;
    }

    uint64_t start = (uint64_t)(uintptr_t)addr;
    if ((uint64_t)len > (UINT64_MAX - start)) {
        return false;
    }
    uint64_t end = start + (uint64_t)len;

    uint64_t kernel_l1 = paging_kernel_l1_table();

    /* Kernel threads store kernel L1 PA directly in thread->address_space (not address_space_t*). */
    if (space_ptr == (const void *)0 || (uint64_t)(uintptr_t)space_ptr == kernel_l1) {
        /* Kernel buffer validation: must fall completely within mapped system RAM. */
        if (start < ROS_RAM_BASE || end > ROS_RAM_END) {
            return false;
        }
        return true;
    }

    const address_space_t *as = (const address_space_t *)space_ptr;
    if (as->root_table == 0ULL || as->root_table == kernel_l1) {
        if (start < ROS_RAM_BASE || end > ROS_RAM_END) {
            return false;
        }
        return true;
    }

    /* User EL0 address-space validation: walk EVERY 4 KB page covered by [start, end). */
    if (!as->active) {
        return false;
    }

    uint64_t first_page = start & ~(PAGE_SIZE - 1ULL);
    uint64_t last_page = (end - 1ULL) & ~(PAGE_SIZE - 1ULL);

    for (uint64_t va = first_page; va <= last_page; va += PAGE_SIZE) {
        uint64_t pa = 0ULL;
        uint64_t desc = 0ULL;
        if (!pt_translate(as->root_table, va, &pa, &desc)) {
            return false;
        }
        uint64_t ap = (desc >> 6) & 0x3ULL;
        if (write_access) {
            /* Only AP_EL0_RW (0b01) permits EL0 writes. */
            if (ap != 1ULL) {
                return false;
            }
        } else {
            /* AP_EL0_RW (0b01) or AP_EL0_RO (0b11) permits EL0 reads. */
            if (ap != 1ULL && ap != 3ULL) {
                return false;
            }
        }
        if (va == last_page) {
            break;
        }
    }

    return true;
}

bool ros_ipc_validate_buffer_for_space(const void *address_space, const void *addr,
                                       size_t len, bool write_access)
{
    return ipc_validate_user_buffer(address_space, addr, len, write_access);
}