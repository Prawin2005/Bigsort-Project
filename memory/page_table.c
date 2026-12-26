#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "page_table.h"
#include "page_allocator.h"

uint64_t pt_alloc_zero_table(void)
{
    uint64_t page = page_alloc();
    if (page == 0ULL) {
        return 0ULL;
    }

    uint64_t *entries = (uint64_t *)(uintptr_t)page;
    for (uint32_t i = 0U; i < PT_ENTRIES; i++) {
        entries[i] = 0ULL;
    }
    __asm__ volatile("dsb ishst" ::: "memory");
    return page;
}

uint64_t pt_perm_to_attrs(uint32_t perms)
{
    uint64_t attrs = DESC_VALID | DESC_PAGE | ATTR_INDX(1) | SH_INNER_SHARE | DESC_AF;

    if ((perms & PAGE_USER) != 0U) {
        /* User page: tagged non-global for ASID isolation; never executable at EL1. */
        attrs |= DESC_NG | DESC_PXN;
        if ((perms & PAGE_WRITE) != 0U) {
            attrs |= AP_EL0_RW;
        } else {
            attrs |= AP_EL0_RO;
        }
        if ((perms & PAGE_EXECUTE) == 0U) {
            attrs |= DESC_UXN;
        }
    } else {
        /* Kernel page: EL0 has no access; never executable at EL0. */
        attrs |= DESC_UXN;
        if ((perms & PAGE_WRITE) != 0U) {
            attrs |= AP_EL1_RW;
        } else {
            attrs |= AP_EL1_RO;
        }
        if ((perms & PAGE_EXECUTE) == 0U) {
            attrs |= DESC_PXN;
        }
    }

    return attrs;
}

#define PT_VA_LIMIT (1ULL << 39) /* T0SZ=25: 39-bit virtual address space */

static inline uint32_t l1_index(uint64_t va) { return (uint32_t)((va >> 30) & 0x1FFU); }
static inline uint32_t l2_index(uint64_t va) { return (uint32_t)((va >> 21) & 0x1FFU); }
static inline uint32_t l3_index(uint64_t va) { return (uint32_t)((va >> 12) & 0x1FFU); }

bool pt_map_page(uint64_t root_l1, uint64_t va, uint64_t pa, uint32_t perms)
{
    if (root_l1 == 0ULL ||
        va >= PT_VA_LIMIT ||
        (va & (PAGE_SIZE - 1ULL)) != 0ULL ||
        (pa & (PAGE_SIZE - 1ULL)) != 0ULL) {
        return false;
    }

    uint64_t *l1 = (uint64_t *)(uintptr_t)root_l1;
    uint32_t i1 = l1_index(va);
    if (i1 != 0U) {
        /* Refuse to mutate shared kernel RAM range (L1[1]) through user mapper. */
        return false;
    }

    bool created_l2 = false;
    bool created_l3 = false;
    uint64_t new_l2 = 0ULL;
    uint64_t new_l3 = 0ULL;

    uint64_t l1e = l1[i1];
    uint64_t *l2;
    if ((l1e & DESC_VALID) == 0ULL) {
        new_l2 = pt_alloc_zero_table();
        if (new_l2 == 0ULL) {
            return false;
        }
        l1[i1] = new_l2 | DESC_VALID | DESC_TABLE;
        l2 = (uint64_t *)(uintptr_t)new_l2;
        created_l2 = true;
    } else if ((l1e & 0x3ULL) == 0x3ULL) {
        l2 = (uint64_t *)(uintptr_t)(l1e & DESC_ADDR_MASK);
    } else {
        return false;
    }

    uint32_t i2 = l2_index(va);
    uint64_t l2e = l2[i2];
    uint64_t *l3;
    if ((l2e & DESC_VALID) == 0ULL) {
        new_l3 = pt_alloc_zero_table();
        if (new_l3 == 0ULL) {
            if (created_l2) {
                l1[i1] = 0ULL;
                page_free(new_l2);
            }
            return false;
        }
        l2[i2] = new_l3 | DESC_VALID | DESC_TABLE;
        l3 = (uint64_t *)(uintptr_t)new_l3;
        created_l3 = true;
    } else if ((l2e & 0x3ULL) == 0x3ULL) {
        l3 = (uint64_t *)(uintptr_t)(l2e & DESC_ADDR_MASK);
    } else {
        /* Do not overwrite a 2 MiB MMIO block descriptor (GIC/UART). */
        if (created_l2) {
            l1[i1] = 0ULL;
            page_free(new_l2);
        }
        return false;
    }

    uint32_t i3 = l3_index(va);
    if ((l3[i3] & DESC_VALID) != 0ULL) {
        if (created_l3) {
            l2[i2] = 0ULL;
            page_free(new_l3);
        }
        if (created_l2) {
            l1[i1] = 0ULL;
            page_free(new_l2);
        }
        return false;
    }

    l3[i3] = (pa & DESC_ADDR_MASK) | pt_perm_to_attrs(perms);
    __asm__ volatile("dsb ishst" ::: "memory");
    return true;
}

bool pt_unmap_page(uint64_t root_l1, uint64_t va, uint64_t *out_pa)
{
    if (root_l1 == 0ULL || va >= PT_VA_LIMIT || (va & (PAGE_SIZE - 1ULL)) != 0ULL) {
        return false;
    }

    uint64_t *l1 = (uint64_t *)(uintptr_t)root_l1;
    uint32_t i1 = l1_index(va);
    if (i1 != 0U || (l1[i1] & 0x3ULL) != 0x3ULL) {
        return false;
    }

    uint64_t *l2 = (uint64_t *)(uintptr_t)(l1[i1] & DESC_ADDR_MASK);
    uint32_t i2 = l2_index(va);
    if ((l2[i2] & 0x3ULL) != 0x3ULL) {
        return false;
    }

    uint64_t *l3 = (uint64_t *)(uintptr_t)(l2[i2] & DESC_ADDR_MASK);
    uint32_t i3 = l3_index(va);
    uint64_t entry = l3[i3];
    if ((entry & 0x3ULL) != 0x3ULL) {
        return false;
    }

    if (out_pa != (uint64_t *)0) {
        *out_pa = entry & DESC_ADDR_MASK;
    }
    l3[i3] = 0ULL;
    __asm__ volatile("dsb ishst; tlbi vmalle1; dsb ish; isb" ::: "memory");
    return true;
}

bool pt_translate(uint64_t root_l1, uint64_t va, uint64_t *out_pa, uint64_t *out_desc)
{
    if (root_l1 == 0ULL || va >= PT_VA_LIMIT) {
        return false;
    }

    uint64_t *l1 = (uint64_t *)(uintptr_t)root_l1;
    uint64_t l1e = l1[l1_index(va)];
    if ((l1e & DESC_VALID) == 0ULL) {
        return false;
    }
    if ((l1e & 0x3ULL) != 0x3ULL) {
        return false;
    }

    uint64_t *l2 = (uint64_t *)(uintptr_t)(l1e & DESC_ADDR_MASK);
    uint64_t l2e = l2[l2_index(va)];
    if ((l2e & DESC_VALID) == 0ULL) {
        return false;
    }
    if ((l2e & 0x3ULL) == 0x1ULL) {
        /* 2 MiB block descriptor */
        if (out_pa != (uint64_t *)0) {
            *out_pa = (l2e & 0x0000FFFFFFE00000ULL) | (va & (BLOCK_2MB_SIZE - 1ULL));
        }
        if (out_desc != (uint64_t *)0) {
            *out_desc = l2e;
        }
        return true;
    }

    uint64_t *l3 = (uint64_t *)(uintptr_t)(l2e & DESC_ADDR_MASK);
    uint64_t l3e = l3[l3_index(va)];
    if ((l3e & 0x3ULL) != 0x3ULL) {
        return false;
    }

    if (out_pa != (uint64_t *)0) {
        *out_pa = (l3e & DESC_ADDR_MASK) | (va & (PAGE_SIZE - 1ULL));
    }
    if (out_desc != (uint64_t *)0) {
        *out_desc = l3e;
    }
    return true;
}

void pt_destroy_user_tables(uint64_t root_l1)
{
    if (root_l1 == 0ULL) {
        return;
    }

    uint64_t *l1 = (uint64_t *)(uintptr_t)root_l1;
    uint64_t l1e = l1[0];

    /* Only walk L1[0] (private user + MMIO table). L1[1] is the shared kernel RAM table. */
    if ((l1e & 0x3ULL) == 0x3ULL) {
        uint64_t l2_pa = l1e & DESC_ADDR_MASK;
        uint64_t *l2 = (uint64_t *)(uintptr_t)l2_pa;

        for (uint32_t i2 = 0U; i2 < PT_ENTRIES; i2++) {
            uint64_t l2e = l2[i2];
            /* Skip invalid entries and 2 MiB MMIO block descriptors (0x1). */
            if ((l2e & 0x3ULL) == 0x3ULL) {
                uint64_t l3_pa = l2e & DESC_ADDR_MASK;
                uint64_t *l3 = (uint64_t *)(uintptr_t)l3_pa;

                for (uint32_t i3 = 0U; i3 < PT_ENTRIES; i3++) {
                    uint64_t l3e = l3[i3];
                    if ((l3e & 0x3ULL) == 0x3ULL) {
                        uint64_t user_pa = l3e & DESC_ADDR_MASK;
                        page_free(user_pa);
                    }
                }
                page_free(l3_pa);
            }
        }
        page_free(l2_pa);
    }

    page_free(root_l1);
}
