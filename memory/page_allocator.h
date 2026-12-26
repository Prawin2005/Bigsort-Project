#ifndef PAGE_ALLOCATOR_H
#define PAGE_ALLOCATOR_H

#include <stdint.h>

typedef enum {
    PAGE_FREE_OK = 0,
    PAGE_FREE_ERR_UNALIGNED = -1,
    PAGE_FREE_ERR_OUT_OF_RANGE = -2,
    PAGE_FREE_ERR_RESERVED = -3,
    PAGE_FREE_ERR_DOUBLE_FREE = -4
} page_free_status_t;

void page_allocator_init(void);
uint64_t page_alloc(void);
void page_free(uint64_t address);
page_free_status_t page_free_checked(uint64_t address);

uint64_t page_free_count(void);
uint64_t page_reserved_count(void);
uint64_t page_total_count(void);

#endif
