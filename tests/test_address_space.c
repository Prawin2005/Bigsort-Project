#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "address_space.h"
#include "virtual_memory.h"
#include "page_allocator.h"
#include "day05_tests.h"
#include "uart.h"

int test_address_space_suite(void)
{
    int pass = 1;
    uint64_t free_before = page_free_count();

    address_space_t *s1 = address_space_create_named("AS_T1");
    address_space_t *s2 = address_space_create_named("AS_T2");
    if (s1 == (address_space_t *)0 || s2 == (address_space_t *)0) {
        uart_puts("[R-OS][TEST] FAIL: address_space_create failed\n");
        return 0;
    }

    if (s1->root_table == s2->root_table || s1->asid == s2->asid || s1->id == s2->id) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: address spaces share root table, ASID, or ID\n");
    }

    /* Reject switching to NULL. */
    if (address_space_switch((address_space_t *)0)) {
        pass = 0;
    }

    uint64_t pa1 = vm_alloc_and_map(s1, USER_DATA_VA, PAGE_READ | PAGE_WRITE | PAGE_USER);
    uint64_t pa2 = vm_alloc_and_map(s2, USER_DATA_VA, PAGE_READ | PAGE_WRITE | PAGE_USER);
    if (pa1 == 0ULL || pa2 == 0ULL || pa1 == pa2) {
        pass = 0;
    }

    uint64_t q1 = 0ULL, q2 = 0ULL;
    if (!vm_query(s1, USER_DATA_VA, &q1, (uint64_t *)0) ||
        !vm_query(s2, USER_DATA_VA, &q2, (uint64_t *)0) ||
        q1 != pa1 || q2 != pa2) {
        pass = 0;
    }

    address_space_destroy(s1);
    address_space_destroy(s2);

    /* Ensure destroyed address spaces cannot be switched into. */
    if (address_space_switch(s1)) {
        pass = 0;
    }

    if (page_free_count() != free_before) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: address space destroy leaked physical pages\n");
    }

    if (pass) {
        uart_puts("[R-OS][TEST] Address space lifecycle & cleanup: PASS\n");
    }
    return pass;
}
