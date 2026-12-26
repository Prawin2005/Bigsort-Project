#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "page_table.h"
#include "virtual_memory.h"
#include "user_mode.h"
#include "day05_tests.h"
#include "uart.h"

extern uint8_t __kernel_start[];

int test_memory_permissions_suite(address_space_t *space_a)
{
    int pass = 1;
    uint64_t desc_code = 0ULL, desc_data = 0ULL, desc_stack = 0ULL, desc_kern = 0ULL;
    uint64_t pa = 0ULL;

    if (!vm_query(space_a, USER_CODE_VA,  &pa, &desc_code)  ||
        !vm_query(space_a, USER_DATA_VA,  &pa, &desc_data)  ||
        !vm_query(space_a, USER_STACK_VA, &pa, &desc_stack) ||
        !vm_query(space_a, (uint64_t)(uintptr_t)__kernel_start, &pa, &desc_kern)) {
        uart_puts("[R-OS][TEST] FAIL: vm_query failed in permission checks\n");
        return 0;
    }

    /* User code: AP_EL0_RO (3), UXN=0, PXN=1, nG=1 */
    if (((desc_code >> 6) & 3ULL) != 3ULL ||
        (desc_code & DESC_UXN) != 0ULL ||
        (desc_code & DESC_PXN) == 0ULL ||
        (desc_code & DESC_NG)  == 0ULL) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: user code descriptor mismatch\n");
    }

    /* User data & stack: AP_EL0_RW (1), UXN=1, PXN=1, nG=1 */
    if (((desc_data >> 6) & 3ULL) != 1ULL || (desc_data & DESC_UXN) == 0ULL || (desc_data & DESC_PXN) == 0ULL ||
        ((desc_stack >> 6) & 3ULL) != 1ULL || (desc_stack & DESC_UXN) == 0ULL || (desc_stack & DESC_PXN) == 0ULL) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: user data/stack descriptor mismatch\n");
    }

    /* Kernel RAM block: AP_EL1_RW (0), UXN=1 (no EL0 access or execution) */
    if (((desc_kern >> 6) & 3ULL) != 0ULL || (desc_kern & DESC_UXN) == 0ULL) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: kernel descriptor mismatch\n");
    }

    /* Hardware EL0 test: writing read-only user code page must fault (Data Abort EC=0x24). */
    address_space_switch(space_a);
    int ro_rc = user_mode_run(USER_CODE_VA, USER_STACK_VA + PAGE_SIZE,
                              USER_OP_WRITE_ADDR, USER_CODE_VA, 0xDEADBEEFULL);
    address_space_switch_kernel();
    if (ro_rc != 1 || user_mode_last_fault_ec() != 0x24U) {
        pass = 0;
        uart_puts("[R-OS][TEST] FAIL: user code write was not denied\n");
    } else {
        uart_puts("[R-OS][TEST] User code read-only protection: PASS\n");
    }

    if (pass) {
        uart_puts("[R-OS][TEST] Hardware descriptor permissions: PASS\n");
    }
    return pass;
}
