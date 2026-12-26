#include <stdint.h>
#include "memory_types.h"
#include "memory_map.h"
#include "page_allocator.h"
#include "uart.h"

#define BITMAP_WORDS (ROS_TOTAL_PAGES / 64ULL) /* 2,048 x 64-bit words = 16 KiB */

/* 0 = free, 1 = allocated or reserved */
static uint64_t g_alloc_bitmap[BITMAP_WORDS];
/* 1 = permanently reserved (cannot be freed) */
static uint64_t g_reserved_bitmap[BITMAP_WORDS];

static uint64_t g_free_pages = 0ULL;
static uint64_t g_reserved_pages = 0ULL;
static uint64_t g_search_hint = 0ULL;

static inline void bitmap_set(uint64_t *bm, uint64_t idx)
{
    bm[idx >> 6] |= (1ULL << (idx & 63ULL));
}

static inline void bitmap_clear(uint64_t *bm, uint64_t idx)
{
    bm[idx >> 6] &= ~(1ULL << (idx & 63ULL));
}

static inline int bitmap_test(const uint64_t *bm, uint64_t idx)
{
    return (bm[idx >> 6] & (1ULL << (idx & 63ULL))) != 0ULL;
}

static void mark_range_reserved(uint64_t start, uint64_t size)
{
    uint64_t end;
    uint64_t aligned_start;
    uint64_t aligned_end;

    if (size == 0ULL || start >= ROS_RAM_END) {
        return;
    }
    end = (size > UINT64_MAX - start) ? UINT64_MAX : (start + size);
    if (end <= ROS_RAM_BASE) {
        return;
    }

    if (start < ROS_RAM_BASE) {
        start = ROS_RAM_BASE;
    }
    if (end > ROS_RAM_END) {
        end = ROS_RAM_END;
    }

    aligned_start = start & ~(PAGE_SIZE - 1ULL);
    aligned_end   = (end + (PAGE_SIZE - 1ULL)) & ~(PAGE_SIZE - 1ULL);

    uint64_t first_idx = (aligned_start - ROS_RAM_BASE) >> PAGE_SHIFT;
    uint64_t last_idx  = (aligned_end - ROS_RAM_BASE) >> PAGE_SHIFT;

    for (uint64_t idx = first_idx; idx < last_idx && idx < ROS_TOTAL_PAGES; idx++) {
        if (!bitmap_test(g_reserved_bitmap, idx)) {
            bitmap_set(g_reserved_bitmap, idx);
            bitmap_set(g_alloc_bitmap, idx);
            g_reserved_pages++;
            if (g_free_pages > 0ULL) {
                g_free_pages--;
            }
        }
    }
}

void page_allocator_init(void)
{
    /* Start with all pages marked reserved/allocated, then unlock MEM_AVAILABLE. */
    for (uint64_t w = 0ULL; w < BITMAP_WORDS; w++) {
        g_alloc_bitmap[w]    = ~0ULL;
        g_reserved_bitmap[w] = ~0ULL;
    }

    g_free_pages     = 0ULL;
    g_reserved_pages = ROS_TOTAL_PAGES;
    g_search_hint    = 0ULL;

    uint32_t count = memory_map_region_count();
    for (uint32_t i = 0U; i < count; i++) {
        const memory_region_t *r = memory_map_get_region(i);
        if (r != (const memory_region_t *)0 && r->type == MEM_AVAILABLE && r->size > 0ULL && r->start < ROS_RAM_END) {
            uint64_t start = r->start;
            uint64_t end   = (r->size > UINT64_MAX - r->start) ? UINT64_MAX : (r->start + r->size);
            if (start < ROS_RAM_BASE) {
                start = ROS_RAM_BASE;
            }
            if (end > ROS_RAM_END) {
                end = ROS_RAM_END;
            }
            uint64_t aligned_start = (start + (PAGE_SIZE - 1ULL)) & ~(PAGE_SIZE - 1ULL);
            uint64_t aligned_end   = end & ~(PAGE_SIZE - 1ULL);
            if (aligned_end > aligned_start) {
                uint64_t first_idx = (aligned_start - ROS_RAM_BASE) >> PAGE_SHIFT;
                uint64_t last_idx  = (aligned_end - ROS_RAM_BASE) >> PAGE_SHIFT;
                for (uint64_t idx = first_idx; idx < last_idx && idx < ROS_TOTAL_PAGES; idx++) {
                    if (bitmap_test(g_reserved_bitmap, idx)) {
                        bitmap_clear(g_reserved_bitmap, idx);
                        bitmap_clear(g_alloc_bitmap, idx);
                        g_reserved_pages--;
                        g_free_pages++;
                    }
                }
            }
        }
    }

    /* Carve out all protected/reserved regions inside RAM. */
    for (uint32_t i = 0U; i < count; i++) {
        const memory_region_t *r = memory_map_get_region(i);
        if (r != (const memory_region_t *)0 &&
            (r->type == MEM_KERNEL || r->type == MEM_BOOT || r->type == MEM_RESERVED)) {
            mark_range_reserved(r->start, r->size);
        }
    }

    uart_puts("[R-OS][ALLOC] Page allocator initialized\n");
    uart_puts("[R-OS][ALLOC] Total pages: ");
    uart_put_u64(ROS_TOTAL_PAGES);
    uart_puts(" | Reserved: ");
    uart_put_u64(g_reserved_pages);
    uart_puts(" | Free pages: ");
    uart_put_u64(g_free_pages);
    uart_puts("\n");
}

uint64_t page_alloc(void)
{
    if (g_free_pages == 0ULL) {
        return 0ULL;
    }

    for (uint64_t pass = 0ULL; pass < 2ULL; pass++) {
        uint64_t start_w = (pass == 0ULL) ? g_search_hint : 0ULL;
        uint64_t end_w   = (pass == 0ULL) ? BITMAP_WORDS  : g_search_hint;

        for (uint64_t w = start_w; w < end_w; w++) {
            uint64_t word = g_alloc_bitmap[w];
            if (word != ~0ULL) {
                uint64_t inv = ~word;
                unsigned int bit = (unsigned int)__builtin_ctzll(inv);
                uint64_t idx = (w << 6) | (uint64_t)bit;
                bitmap_set(g_alloc_bitmap, idx);
                g_free_pages--;
                g_search_hint = w;
                return ROS_RAM_BASE + (idx << PAGE_SHIFT);
            }
        }
    }

    return 0ULL;
}

page_free_status_t page_free_checked(uint64_t address)
{
    if ((address & (PAGE_SIZE - 1ULL)) != 0ULL) {
        return PAGE_FREE_ERR_UNALIGNED;
    }

    if (address < ROS_RAM_BASE || address >= ROS_RAM_END) {
        return PAGE_FREE_ERR_OUT_OF_RANGE;
    }

    uint64_t idx = (address - ROS_RAM_BASE) >> PAGE_SHIFT;

    if (bitmap_test(g_reserved_bitmap, idx)) {
        return PAGE_FREE_ERR_RESERVED;
    }

    if (!bitmap_test(g_alloc_bitmap, idx)) {
        return PAGE_FREE_ERR_DOUBLE_FREE;
    }

    bitmap_clear(g_alloc_bitmap, idx);
    g_free_pages++;
    uint64_t word_idx = idx >> 6;
    if (word_idx < g_search_hint) {
        g_search_hint = word_idx;
    }
    return PAGE_FREE_OK;
}

void page_free(uint64_t address)
{
    page_free_status_t st = page_free_checked(address);
    if (st != PAGE_FREE_OK) {
        uart_puts("[R-OS][ALLOC] Rejected invalid page_free(");
        uart_put_hex64(address);
        uart_puts(")\n");
    }
}

uint64_t page_free_count(void)
{
    return g_free_pages;
}

uint64_t page_reserved_count(void)
{
    return g_reserved_pages;
}

uint64_t page_total_count(void)
{
    return ROS_TOTAL_PAGES;
}
