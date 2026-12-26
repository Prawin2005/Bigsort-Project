#ifndef MEMORY_MAP_H
#define MEMORY_MAP_H

#include <stdint.h>
#include "memory_types.h"

#define MAX_MEMORY_REGIONS 16U

void memory_map_init(void);
void memory_map_print(void);

uint64_t memory_map_ram_base(void);
uint64_t memory_map_ram_size(void);
uint32_t memory_map_region_count(void);
const memory_region_t *memory_map_get_region(uint32_t index);

#endif
