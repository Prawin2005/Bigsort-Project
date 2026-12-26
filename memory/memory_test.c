#include <stdint.h>
#include "memory_types.h"
#include "memory_test.h"
#include "page_allocator.h"
#include "paging.h"
#include "uart.h"

extern uint8_t __kernel_start[];

static const char *status_name(page_free_status_t st)
{
    switch (st) {
    case PAGE_FREE_OK:              return "OK";
    case PAGE_FREE_ERR_UNALIGNED:   return "UNALIGNED";
    case PAGE_FREE_ERR_OUT_OF_RANGE:return "OUT_OF_RANGE";
    case PAGE_FREE_ERR_RESERVED:    return "RESERVED";
    case PAGE_FREE_ERR_DOUBLE_FREE: return "DOUBLE_FREE";
    default:                        return "UNKNOWN";
    }
}

int kernel_memory_test(void)
{
    int all_passed = 1;
    uint64_t pages[5];

    uart_puts("[R-OS][TEST] Allocation test started\n");

    /* Test A: Initial free-page count */
    uint64_t initial_free = page_free_count();
    uart_puts("[R-OS][TEST] A: Initial free pages = ");
    uart_put_u64(initial_free);
    uart_puts(" (reserved = ");
    uart_put_u64(page_reserved_count());
    uart_puts(")\n");
    if (initial_free == 0ULL) {
        uart_puts("[R-OS][TEST] FAIL: Initial free page count is zero\n");
        all_passed = 0;
    }

    /* Test B: Allocate five pages sequentially and verify R/W through live MMU */
    int alloc_ok = 1;
    for (int i = 0; i < 5; i++) {
        pages[i] = page_alloc();
        if (pages[i] == 0ULL || (pages[i] & (PAGE_SIZE - 1ULL)) != 0ULL) {
            alloc_ok = 0;
            all_passed = 0;
            uart_puts("[R-OS][ALLOC] Page allocation failed\n");
        } else {
            volatile uint64_t *word = (volatile uint64_t *)(uintptr_t)pages[i];
            uint64_t pattern = 0x524F533034500000ULL | (uint64_t)i;
            *word = pattern;
            if (*word != pattern) {
                alloc_ok = 0;
                all_passed = 0;
            }
            uart_puts("[R-OS][ALLOC] Page allocated: ");
            uart_put_hex64(pages[i]);
            uart_puts("\n");
        }
    }
    if (alloc_ok && page_free_count() == initial_free - 5ULL) {
        uart_puts("[R-OS][TEST] Allocation successful\n");
    } else {
        all_passed = 0;
        uart_puts("[R-OS][TEST] FAIL: Allocation verification mismatch\n");
    }

    /* Test C: Release the five pages and confirm free count restored */
    for (int i = 0; i < 5; i++) {
        page_free(pages[i]);
    }
    if (page_free_count() == initial_free) {
        uart_puts("[R-OS][TEST] Release successful (free=");
        uart_put_u64(page_free_count());
        uart_puts(")\n");
    } else {
        all_passed = 0;
        uart_puts("[R-OS][TEST] FAIL: Free count did not return to initial value\n");
    }

    /* Test D: Reallocate a released page */
    uint64_t realloc_page = page_alloc();
    if (realloc_page == pages[0]) {
        uart_puts("[R-OS][TEST] Reallocation successful (");
        uart_put_hex64(realloc_page);
        uart_puts(")\n");
        page_free(realloc_page);
    } else if (realloc_page != 0ULL) {
        uart_puts("[R-OS][TEST] Reallocation succeeded at ");
        uart_put_hex64(realloc_page);
        uart_puts("\n");
        page_free(realloc_page);
    } else {
        all_passed = 0;
        uart_puts("[R-OS][TEST] FAIL: Reallocation returned 0\n");
    }

    /* Test F (before exhaustion reset): Invalid release & double-free checks */
    uint64_t before_invalid = page_free_count();
    page_free_status_t st_unaligned = page_free_checked(0x40400001ULL);
    page_free_status_t st_low       = page_free_checked(0x30000000ULL);
    page_free_status_t st_high      = page_free_checked(ROS_RAM_END);
    page_free_status_t st_dtb       = page_free_checked(ROS_DTB_BASE);
    page_free_status_t st_kernel    = page_free_checked((uint64_t)(uintptr_t)__kernel_start);
    page_free_status_t st_double    = page_free_checked(pages[0]); /* already freed in Test C */

    int invalid_ok = (st_unaligned == PAGE_FREE_ERR_UNALIGNED) &&
                     (st_low       == PAGE_FREE_ERR_OUT_OF_RANGE) &&
                     (st_high      == PAGE_FREE_ERR_OUT_OF_RANGE) &&
                     (st_dtb       == PAGE_FREE_ERR_RESERVED) &&
                     (st_kernel    == PAGE_FREE_ERR_RESERVED) &&
                     (st_double    == PAGE_FREE_ERR_DOUBLE_FREE) &&
                     (page_free_count() == before_invalid);

    uart_puts("[R-OS][TEST] F: unaligned=");
    uart_puts(status_name(st_unaligned));
    uart_puts(" low=");
    uart_puts(status_name(st_low));
    uart_puts(" high=");
    uart_puts(status_name(st_high));
    uart_puts(" dtb=");
    uart_puts(status_name(st_dtb));
    uart_puts(" kernel=");
    uart_puts(status_name(st_kernel));
    uart_puts(" double=");
    uart_puts(status_name(st_double));
    uart_puts("\n");

    if (invalid_ok) {
        uart_puts("[R-OS][TEST] Invalid release rejected\n");
    } else {
        all_passed = 0;
        uart_puts("[R-OS][TEST] FAIL: Invalid release handling mismatch\n");
    }

    /* Test E: Full exhaustion test (prints sample + summary so UART isn't flooded) */
    uart_puts("[R-OS][TEST] Memory exhaustion test started\n");
    uint64_t exhaust_count = 0ULL;
    uint64_t first_addr = 0ULL;
    uint64_t last_addr  = 0ULL;
    uint64_t addr;

    while ((addr = page_alloc()) != 0ULL) {
        if (exhaust_count == 0ULL) {
            first_addr = addr;
        }
        if (exhaust_count < 3ULL) {
            uart_puts("[R-OS][ALLOC] Page allocation successful: ");
            uart_put_hex64(addr);
            uart_puts("\n");
        }
        last_addr = addr;
        exhaust_count++;
    }

    uint64_t post_exhaust_alloc = page_alloc();
    uart_puts("[R-OS][ALLOC] No free pages available (allocated ");
    uart_put_u64(exhaust_count);
    uart_puts(" pages, first=");
    uart_put_hex64(first_addr);
    uart_puts(", last=");
    uart_put_hex64(last_addr);
    uart_puts(")\n");

    if (exhaust_count == initial_free && page_free_count() == 0ULL && post_exhaust_alloc == 0ULL) {
        uart_puts("[R-OS][TEST] Exhaustion handled correctly\n");
    } else {
        all_passed = 0;
        uart_puts("[R-OS][TEST] FAIL: Exhaustion count mismatch\n");
    }

    /* Restore allocator bitmap cleanly for subsequent kernel subsystems. */
    page_allocator_init();

    if (all_passed && paging_mmu_enabled()) {
        uart_puts("[R-OS][MEM] Memory tests completed (ALL PASS, MMU active)\n");
        return 1;
    } else {
        uart_puts("[R-OS][MEM] Memory tests completed (CHECK FAILURES)\n");
        return 0;
    }
}
