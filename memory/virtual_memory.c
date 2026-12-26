#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "virtual_memory.h"
#include "page_table.h"
#include "page_allocator.h"

bool vm_map_page(address_space_t *space, uint64_t va, uint64_t pa, uint32_t perms)
{
    if (space == (address_space_t *)0 || !space->active) {
        return false;
    }
    return pt_map_page(space->root_table, va, pa, perms);
}

bool vm_unmap_page(address_space_t *space, uint64_t va, uint64_t *out_pa)
{
    if (space == (address_space_t *)0 || !space->active) {
        return false;
    }
    return pt_unmap_page(space->root_table, va, out_pa);
}

uint64_t vm_alloc_and_map(address_space_t *space, uint64_t va, uint32_t perms)
{
    if (space == (address_space_t *)0 || !space->active) {
        return 0ULL;
    }

    uint64_t pa = page_alloc();
    if (pa == 0ULL) {
        return 0ULL;
    }

    uint64_t *p = (uint64_t *)(uintptr_t)pa;
    for (uint32_t i = 0U; i < (PAGE_SIZE / 8ULL); i++) {
        p[i] = 0ULL;
    }

    if (!pt_map_page(space->root_table, va, pa, perms)) {
        page_free(pa);
        return 0ULL;
    }

    return pa;
}

bool vm_query(address_space_t *space, uint64_t va, uint64_t *out_pa, uint64_t *out_desc)
{
    if (space == (address_space_t *)0 || !space->active) {
        return false;
    }
    return pt_translate(space->root_table, va, out_pa, out_desc);
}
