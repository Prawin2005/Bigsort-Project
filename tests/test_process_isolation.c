#include <stdint.h>
#include <stdbool.h>
#include "memory_types.h"
#include "address_space.h"
#include "virtual_memory.h"
#include "page_allocator.h"
#include "user_mode.h"
#include "day05_tests.h"
#include "uart.h"

extern uint8_t __kernel_start[];

typedef struct {
    address_space_t *space;
    uint64_t pa_code;
    uint64_t pa_data;
    uint64_t pa_heap;
    uint64_t pa_stack;
} test_proc_t;

static void sync_code_caches(uint64_t addr, uint64_t size)
{
    uint64_t ctr;
    __asm__ volatile("mrs %0, CTR_EL0" : "=r"(ctr));
    uint64_t line = 4ULL << ((ctr >> 16) & 0xFULL);
    uint64_t start = addr & ~(line - 1ULL);
    uint64_t end = addr + size;

    for (uint64_t p = start; p < end; p += line) {
        __asm__ volatile("dc cvau, %0" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb ish; ic iallu; dsb ish; isb" ::: "memory");
}

static bool copy_user_program(uint64_t dst_pa)
{
    uint64_t size = (uint64_t)(uintptr_t)(el0_test_program_end - el0_test_program_start);
    if (size == 0ULL || size > PAGE_SIZE) {
        return false;
    }
    uint8_t *dst = (uint8_t *)(uintptr_t)dst_pa;
    for (uint64_t i = 0ULL; i < size; i++) {
        dst[i] = el0_test_program_start[i];
    }
    sync_code_caches(dst_pa, size);
    return true;
}

static bool setup_process(test_proc_t *proc, const char *name, const char *label)
{
    uart_puts("[R-OS][AS] Creating ");
    uart_puts(label);
    uart_puts("\n");

    proc->space = address_space_create_named(name);
    if (proc->space == (address_space_t *)0) {
        return false;
    }

    uart_puts("[R-OS][AS] ");
    uart_puts(label);
    uart_puts(" page table created (L1=");
    uart_put_hex64(proc->space->root_table);
    uart_puts(", ASID=");
    uart_put_u64((uint64_t)proc->space->asid);
    uart_puts(")\n");

    proc->pa_code  = vm_alloc_and_map(proc->space, USER_CODE_VA,  PAGE_READ | PAGE_EXECUTE | PAGE_USER);
    proc->pa_data  = vm_alloc_and_map(proc->space, USER_DATA_VA,  PAGE_READ | PAGE_WRITE   | PAGE_USER);
    proc->pa_heap  = vm_alloc_and_map(proc->space, USER_HEAP_VA,  PAGE_READ | PAGE_WRITE   | PAGE_USER);
    proc->pa_stack = vm_alloc_and_map(proc->space, USER_STACK_VA, PAGE_READ | PAGE_WRITE   | PAGE_USER);

    if (proc->pa_code == 0ULL || proc->pa_data == 0ULL ||
        proc->pa_heap == 0ULL || proc->pa_stack == 0ULL) {
        address_space_destroy(proc->space);
        proc->space = (address_space_t *)0;
        return false;
    }

    if (!copy_user_program(proc->pa_code)) {
        address_space_destroy(proc->space);
        proc->space = (address_space_t *)0;
        return false;
    }

    uart_puts("[R-OS][AS] ");
    uart_puts(label);
    uart_puts(" mappings initialized (data_pa=");
    uart_put_hex64(proc->pa_data);
    uart_puts(")\n");
    return true;
}

int test_process_isolation_suite(void)
{
    int all_pass = 1;
    uint64_t free_before = page_free_count();
    test_proc_t proc_a = {0};
    test_proc_t proc_b = {0};

    const uint64_t secret_a = 0xAAAA111122223333ULL;
    const uint64_t secret_b = 0xBBBB444455556666ULL;
    const uint64_t user_sp  = USER_STACK_VA + PAGE_SIZE;

    uart_puts("[R-OS][MM] Address space initialization\n");

    if (!test_address_space_suite()) {
        all_pass = 0;
    }

    if (!setup_process(&proc_a, "A", "Process A")) {
        uart_puts("[R-OS][TEST] FAIL: Process A setup failed\n");
        return 0;
    }
    if (!setup_process(&proc_b, "B", "Process B")) {
        address_space_destroy(proc_a.space);
        uart_puts("[R-OS][TEST] FAIL: Process B setup failed\n");
        return 0;
    }

    /* Confirm zero unintended physical frame sharing. */
    if (proc_a.pa_code == proc_b.pa_code || proc_a.pa_data == proc_b.pa_data ||
        proc_a.pa_heap == proc_b.pa_heap || proc_a.pa_stack == proc_b.pa_stack) {
        all_pass = 0;
        uart_puts("[R-OS][TEST] FAIL: Process A and B share physical frames\n");
    }

    /* Test A: Process A normal EL0 read/write (data + heap + stack) */
    address_space_switch(proc_a.space);
    int rc_a = user_mode_run(USER_CODE_VA, user_sp, USER_OP_WRITE_READ_DATA, secret_a, 0ULL);
    uint64_t val_a = user_mode_last_result();
    int rc_a_hs = user_mode_run(USER_CODE_VA, user_sp, USER_OP_HEAP_STACK_TEST, 0x123456789ABCDEF0ULL, 0ULL);
    uint64_t hs_a = user_mode_last_result();
    if (rc_a == 0 && val_a == secret_a && rc_a_hs == 0 && hs_a == 0ULL) {
        uart_puts("[R-OS][TEST] Process A normal access: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Process A normal access: FAIL\n");
    }

    /* Test B: Process B normal EL0 read/write at the exact same virtual addresses */
    address_space_switch(proc_b.space);
    int rc_b_before = user_mode_run(USER_CODE_VA, user_sp, USER_OP_READ_DATA, 0ULL, 0ULL);
    uint64_t b_initial = user_mode_last_result();
    int rc_b = user_mode_run(USER_CODE_VA, user_sp, USER_OP_WRITE_READ_DATA, secret_b, 0ULL);
    uint64_t val_b = user_mode_last_result();
    int rc_b_hs = user_mode_run(USER_CODE_VA, user_sp, USER_OP_HEAP_STACK_TEST, 0x0FEDCBA987654321ULL, 0ULL);
    uint64_t hs_b = user_mode_last_result();
    if (rc_b_before == 0 && b_initial == 0ULL && rc_b == 0 && val_b == secret_b && rc_b_hs == 0 && hs_b == 0ULL) {
        uart_puts("[R-OS][TEST] Process B normal access: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Process B normal access: FAIL\n");
    }

    /* Test C: Process A attempts to read Process B's private physical memory frame at EL0 */
    address_space_switch(proc_a.space);
    int rc_ab = user_mode_run(USER_CODE_VA, user_sp, USER_OP_READ_ADDR, proc_b.pa_data, 0ULL);
    if (rc_ab == 1 && user_mode_last_fault_ec() == 0x24U && user_mode_last_fault_far() == proc_b.pa_data) {
        uart_puts("[R-OS][TEST] Process A -> Process B: DENIED\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Process A -> Process B: FAIL\n");
    }

    /* Test D: Process B attempts to write to Process A's private physical memory frame at EL0 */
    address_space_switch(proc_b.space);
    int rc_ba = user_mode_run(USER_CODE_VA, user_sp, USER_OP_WRITE_ADDR, proc_a.pa_data, 0xBAD0ULL);
    if (rc_ba == 1 && user_mode_last_fault_ec() == 0x24U && user_mode_last_fault_far() == proc_a.pa_data) {
        uart_puts("[R-OS][TEST] Process B -> Process A: DENIED\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Process B -> Process A: FAIL\n");
    }

    /* Test E: Process A attempts to write to protected kernel memory at EL0 */
    uint64_t kern_addr = (uint64_t)(uintptr_t)__kernel_start;
    address_space_switch(proc_a.space);
    int rc_kern = user_mode_run(USER_CODE_VA, user_sp, USER_OP_WRITE_ADDR, kern_addr, 0xDEADULL);
    if (rc_kern == 1 && user_mode_last_fault_ec() == 0x24U && user_mode_last_fault_far() == kern_addr) {
        uart_puts("[R-OS][TEST] Kernel memory protection: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Kernel memory protection: FAIL\n");
    }

    /* Test F: Execute protection — write a valid SVC #0 instruction into Data page (UXN=1) and jump to it */
    *(volatile uint32_t *)(uintptr_t)proc_a.pa_data = 0xD4000001U; /* svc #0 */
    sync_code_caches(proc_a.pa_data, sizeof(uint32_t));
    address_space_switch(proc_a.space);
    int rc_exec = user_mode_run(USER_CODE_VA, user_sp, USER_OP_EXEC_ADDR, USER_DATA_VA, 0ULL);
    if (rc_exec == 1 && user_mode_last_fault_ec() == 0x20U && user_mode_last_fault_far() == USER_DATA_VA) {
        uart_puts("[R-OS][TEST] Execute protection: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Execute protection: FAIL\n");
    }

    /* Test G: Address-space switching preserves each process's own data at USER_DATA_VA */
    *(volatile uint64_t *)(uintptr_t)proc_a.pa_data = secret_a; /* restore after Test F wrote svc #0 */
    address_space_switch(proc_a.space);
    int sw1 = user_mode_run(USER_CODE_VA, user_sp, USER_OP_READ_DATA, 0ULL, 0ULL);
    uint64_t seen_a1 = user_mode_last_result();

    address_space_switch(proc_b.space);
    int sw2 = user_mode_run(USER_CODE_VA, user_sp, USER_OP_READ_DATA, 0ULL, 0ULL);
    uint64_t seen_b = user_mode_last_result();

    address_space_switch(proc_a.space);
    int sw3 = user_mode_run(USER_CODE_VA, user_sp, USER_OP_READ_DATA, 0ULL, 0ULL);
    uint64_t seen_a2 = user_mode_last_result();

    if (sw1 == 0 && seen_a1 == secret_a &&
        sw2 == 0 && seen_b  == secret_b &&
        sw3 == 0 && seen_a2 == secret_a) {
        uart_puts("[R-OS][AS] Address-space switching: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][AS] Address-space switching: FAIL\n");
    }

    /* Extra descriptor & EL0 read-only code page checks */
    if (!test_memory_permissions_suite(proc_a.space)) {
        all_pass = 0;
    }

    /* Switch back to kernel base address space and reclaim all user pages & tables */
    address_space_switch_kernel();
    address_space_destroy(proc_a.space);
    address_space_destroy(proc_b.space);

    if (page_free_count() != free_before) {
        all_pass = 0;
        uart_puts("[R-OS][TEST] FAIL: Process cleanup leaked pages\n");
    } else {
        uart_puts("[R-OS][AS] Process cleanup reclaimed all pages (free=");
        uart_put_u64(page_free_count());
        uart_puts(")\n");
    }

    if (all_pass) {
        uart_puts("[R-OS][TEST] User memory isolation verified\n");
    } else {
        uart_puts("[R-OS][TEST] User memory isolation FAILED\n");
    }

    return all_pass;
}
