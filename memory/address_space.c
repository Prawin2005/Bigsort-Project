#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "address_space.h"
#include "page_table.h"
#include "paging.h"
#include "page_allocator.h"

static address_space_t g_spaces[MAX_ADDRESS_SPACES];
static uint64_t g_next_id = 1ULL;
static uint16_t g_next_asid = 1U;
static address_space_t *g_current_space = (address_space_t *)0;

static void copy_name(char *dst, const char *src, uint32_t max_len)
{
    uint32_t i = 0U;
    if (src != (const char *)0) {
        while (src[i] != '\0' && i + 1U < max_len) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

address_space_t *address_space_create_named(const char *name)
{
    address_space_t *slot = (address_space_t *)0;
    for (uint32_t i = 0U; i < MAX_ADDRESS_SPACES; i++) {
        if (!g_spaces[i].active) {
            slot = &g_spaces[i];
            break;
        }
    }
    if (slot == (address_space_t *)0) {
        return (address_space_t *)0;
    }

    uint64_t kernel_l2_ram = paging_kernel_l2_ram_table();
    if (kernel_l2_ram == 0ULL || g_next_asid > 255U) {
        return (address_space_t *)0;
    }

    uint64_t root_l1 = pt_alloc_zero_table();
    if (root_l1 == 0ULL) {
        return (address_space_t *)0;
    }

    uint64_t l2_low_pa = pt_alloc_zero_table();
    if (l2_low_pa == 0ULL) {
        page_free(root_l1);
        return (address_space_t *)0;
    }

    /* Map EL1-only MMIO blocks (GICv2 & PL011 UART0) inside this space's L2_low. */
    uint64_t *l2_low = (uint64_t *)(uintptr_t)l2_low_pa;
    uint64_t mmio_attrs = DESC_VALID | DESC_BLOCK | ATTR_INDX(0) | AP_EL1_RW |
                          SH_NON_SHARE | DESC_AF | DESC_PXN | DESC_UXN;
    l2_low[ROS_GIC_MMIO_BASE  >> BLOCK_2MB_SHIFT] =
        (ROS_GIC_MMIO_BASE  & ~(BLOCK_2MB_SIZE - 1ULL)) | mmio_attrs;
    l2_low[ROS_UART_MMIO_BASE >> BLOCK_2MB_SHIFT] =
        (ROS_UART_MMIO_BASE & ~(BLOCK_2MB_SIZE - 1ULL)) | mmio_attrs;

    /* Install private L1[0] (user + MMIO) and shared EL1-only L1[1] (kernel RAM). */
    uint64_t *l1 = (uint64_t *)(uintptr_t)root_l1;
    l1[0] = l2_low_pa | DESC_VALID | DESC_TABLE;
    l1[1] = kernel_l2_ram | DESC_VALID | DESC_TABLE;
    __asm__ volatile("dsb ishst" ::: "memory");

    slot->root_table = root_l1;
    slot->asid       = g_next_asid++;
    slot->id         = g_next_id++;
    slot->active     = true;
    slot->faulted    = false;
    copy_name(slot->name, name, sizeof(slot->name));
    return slot;
}

address_space_t *address_space_create(void)
{
    return address_space_create_named("proc");
}

void address_space_destroy(address_space_t *space)
{
    if (space == (address_space_t *)0 || !space->active) {
        return;
    }

    /* Never free the active TTBR0 table while CPU is using it. */
    if (g_current_space == space) {
        address_space_switch_kernel();
    }

    pt_destroy_user_tables(space->root_table);
    space->root_table = 0ULL;
    space->asid       = 0U;
    space->id         = 0ULL;
    space->active     = false;
    space->faulted    = false;
    space->name[0]    = '\0';
}

bool address_space_switch(address_space_t *space)
{
    if (space == (address_space_t *)0 || !space->active || space->root_table == 0ULL) {
        return false;
    }

    uint64_t *l1 = (uint64_t *)(uintptr_t)space->root_table;
    if ((l1[1] & 0x3ULL) != 0x3ULL) {
        /* Refuse switching to an address space missing EL1 kernel mappings. */
        return false;
    }

    uint64_t ttbr0 = ((uint64_t)space->asid << 48) |
                     (space->root_table & 0x0000FFFFFFFFFFFFULL);

    __asm__ volatile(
        "dsb ish\n"
        "msr TTBR0_EL1, %0\n"
        "isb\n"
        "tlbi vmalle1\n"
        "dsb ish\n"
        "isb\n"
        :
        : "r"(ttbr0)
        : "memory"
    );

    g_current_space = space;
    return true;
}

void address_space_switch_kernel(void)
{
    uint64_t kernel_l1 = paging_kernel_l1_table();
    if (kernel_l1 == 0ULL) {
        return;
    }

    __asm__ volatile(
        "dsb ish\n"
        "msr TTBR0_EL1, %0\n"
        "isb\n"
        "tlbi vmalle1\n"
        "dsb ish\n"
        "isb\n"
        :
        : "r"(kernel_l1)
        : "memory"
    );

    g_current_space = (address_space_t *)0;
}

address_space_t *address_space_current(void)
{
    return g_current_space;
}
