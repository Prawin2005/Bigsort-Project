#ifndef VIRTUAL_MEMORY_H
#define VIRTUAL_MEMORY_H

#include <stdint.h>
#include <stdbool.h>
#include "address_space.h"

/* Standard user virtual address layout (per Day 05 spec Sections 6 & 7) */
#define USER_CODE_VA   0x0000000000400000ULL
#define USER_DATA_VA   0x0000000000500000ULL
#define USER_HEAP_VA   0x0000000000600000ULL
#define USER_STACK_VA  0x0000000000700000ULL

bool vm_map_page(address_space_t *space, uint64_t va, uint64_t pa, uint32_t perms);
bool vm_unmap_page(address_space_t *space, uint64_t va, uint64_t *out_pa);
uint64_t vm_alloc_and_map(address_space_t *space, uint64_t va, uint32_t perms);
bool vm_query(address_space_t *space, uint64_t va, uint64_t *out_pa, uint64_t *out_desc);

#endif
