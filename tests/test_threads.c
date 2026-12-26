#include <stdint.h>
#include <stdbool.h>
#include "thread.h"
#include "thread_queue.h"
#include "scheduler.h"
#include "page_allocator.h"
#include "day06_tests.h"
#include "uart.h"

extern uint64_t switch_with_sentinels(uint64_t seed, uint64_t is_block);

static thread_t *g_thread_a = (thread_t *)0;
static thread_t *g_thread_b = (thread_t *)0;
static thread_t *g_thread_c = (thread_t *)0;

static volatile uint32_t g_a_runs = 0U;
static volatile uint32_t g_b_runs = 0U;
static volatile uint32_t g_c_runs = 0U;
static volatile uint32_t g_a_blocked = 0U;
static volatile uint32_t g_a_ran_while_blocked = 0U;
static volatile uint32_t g_c_ran_after_exit = 0U;
static volatile uint32_t g_c_exited = 0U;
static volatile uint64_t g_reg_mismatches = 0ULL;
static volatile int g_invalid_ops_ok = 1;

/* Execution trace ring (records exact order of thread executions). */
static char g_trace[16];
static uint32_t g_trace_len = 0U;

static void record_trace(char ch)
{
    if (g_trace_len < 15U) {
        g_trace[g_trace_len++] = ch;
        g_trace[g_trace_len] = '\0';
    }
}

static void thread_c_entry(void)
{
    g_c_runs++;
    record_trace('C');
    uart_puts("[R-OS][THREAD] Test thread started\n");
    if (g_c_exited != 0U) {
        g_c_ran_after_exit = 1U;
    }
    uart_puts("[R-OS][THREAD] Test thread completed\n");
    g_c_exited = 1U;
    thread_exit();
}

static void thread_a_entry(void)
{
    /* Run 1: yield with callee-saved register sentinel verification */
    g_a_runs++;
    record_trace('A');
    uart_puts("[R-OS][THREAD] Thread A executing\n");
    g_reg_mismatches += switch_with_sentinels(0x1111000000000000ULL, 0ULL);

    /* Run 2: confirm alternation after Thread B and Thread C ran; test invalid wake on READY/RUNNING */
    g_a_runs++;
    record_trace('A');
    uart_puts("[R-OS][THREAD] Thread A executing\n");
    if (thread_wake_checked(g_thread_a) || scheduler_enqueue(g_thread_a)) {
        g_invalid_ops_ok = 0;
    }
    if (g_c_exited != 0U) {
        if (g_thread_c->state != THREAD_TERMINATED ||
            thread_wake_checked(g_thread_c) || scheduler_enqueue(g_thread_c)) {
            g_invalid_ops_ok = 0;
        }
    }
    g_reg_mismatches += switch_with_sentinels(0xAAAA000000000000ULL, 0ULL);

    /* Run 3: block Thread A and verify registers preserved across block->wake */
    g_a_runs++;
    record_trace('A');
    g_a_blocked = 1U;
    g_reg_mismatches += switch_with_sentinels(0x3333000000000000ULL, 1ULL);

    /* Run 4: resumed after Thread B woke Thread A */
    if (g_a_blocked != 0U) {
        g_a_ran_while_blocked = 1U;
    }
    g_a_runs++;
    record_trace('A');
    uart_puts("[R-OS][THREAD] Thread A resumed after wake\n");
    thread_exit();
}

static void thread_b_entry(void)
{
    /* Run 1: yield back to Thread A with distinct register sentinels */
    g_b_runs++;
    record_trace('B');
    uart_puts("[R-OS][THREAD] Thread B executing\n");
    g_reg_mismatches += switch_with_sentinels(0x2222000000000000ULL, 0ULL);

    /* Run 2: yield while A prepares to block */
    g_b_runs++;
    record_trace('B');
    uart_puts("[R-OS][THREAD] Thread B executing\n");
    g_reg_mismatches += switch_with_sentinels(0xBBBB000000000000ULL, 0ULL);

    /* Run 3: A is now BLOCKED; prove B runs without A getting scheduled and BLOCKED enqueue is rejected */
    g_b_runs++;
    record_trace('B');
    uart_puts("[R-OS][THREAD] Thread B executing while Thread A is blocked\n");
    if (g_thread_a->state != THREAD_BLOCKED || scheduler_enqueue(g_thread_a)) {
        g_invalid_ops_ok = 0;
    }
    g_reg_mismatches += switch_with_sentinels(0x4444000000000000ULL, 0ULL);

    /* Run 4: A is still BLOCKED; now wake Thread A and yield to it */
    g_b_runs++;
    record_trace('B');
    if (g_a_blocked == 1U) {
        uart_puts("[R-OS][THREAD] Thread B waking Thread A\n");
        g_a_blocked = 0U;
        if (!thread_wake_checked(g_thread_a)) {
            g_invalid_ops_ok = 0;
        }
        /* Duplicate wake while already READY must be rejected. */
        if (thread_wake_checked(g_thread_a) || scheduler_enqueue(g_thread_a)) {
            g_invalid_ops_ok = 0;
        }
    }
    g_reg_mismatches += switch_with_sentinels(0x5555000000000000ULL, 0ULL);

    /* Run 5: exit cleanly */
    g_b_runs++;
    record_trace('B');
    thread_exit();
}

int test_threads_suite(void)
{
    int all_pass = 1;
    uint64_t free_before = page_free_count();

    g_a_runs = 0U;
    g_b_runs = 0U;
    g_c_runs = 0U;
    g_a_blocked = 0U;
    g_a_ran_while_blocked = 0U;
    g_c_ran_after_exit = 0U;
    g_c_exited = 0U;
    g_reg_mismatches = 0ULL;
    g_invalid_ops_ok = 1;
    g_trace_len = 0U;
    g_trace[0] = '\0';

    scheduler_init();

    g_thread_a = thread_create_named("Thread A", thread_a_entry);
    g_thread_b = thread_create_named("Thread B", thread_b_entry);
    g_thread_c = thread_create_named("Test thread", thread_c_entry);

    if (g_thread_a == (thread_t *)0 || g_thread_b == (thread_t *)0 || g_thread_c == (thread_t *)0) {
        uart_puts("[R-OS][TEST] FAIL: thread_create failed\n");
        return 0;
    }

    /* Verify independent 16-byte aligned stacks and duplicate enqueue rejection. */
    if (g_thread_a->stack_base == g_thread_b->stack_base ||
        g_thread_a->stack_base == g_thread_c->stack_base ||
        g_thread_b->stack_base == g_thread_c->stack_base ||
        (g_thread_a->stack_pointer & 0xFULL) != 0ULL ||
        (g_thread_b->stack_pointer & 0xFULL) != 0ULL ||
        (g_thread_c->stack_pointer & 0xFULL) != 0ULL) {
        all_pass = 0;
    }
    if (scheduler_enqueue(g_thread_a)) {
        g_invalid_ops_ok = 0;
    }

    scheduler_start();

    uart_puts("[R-OS][SCHED] Execution trace: ");
    uart_puts(g_trace);
    uart_puts(" (switches=");
    uart_put_u64(scheduler_switch_count());
    uart_puts(")\n");

    if (g_a_runs == 4U && g_b_runs == 5U && g_c_runs == 1U) {
        uart_puts("[R-OS][TEST] Thread yield: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Thread yield: FAIL\n");
    }

    if (g_reg_mismatches == 0ULL) {
        uart_puts("[R-OS][TEST] Context save: PASS\n");
        uart_puts("[R-OS][TEST] Context restore: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Context save/restore: FAIL\n");
    }

    if (g_a_ran_while_blocked == 0U && g_a_blocked == 0U) {
        uart_puts("[R-OS][TEST] Thread block: PASS\n");
        uart_puts("[R-OS][TEST] Thread wake: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Thread block/wake: FAIL\n");
    }

    if (g_c_exited == 1U && g_c_ran_after_exit == 0U && g_c_runs == 1U) {
        uart_puts("[R-OS][TEST] Thread exit: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Thread exit: FAIL\n");
    }

    if (g_invalid_ops_ok) {
        uart_puts("[R-OS][TEST] Invalid state transitions rejected: PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] Invalid state transitions rejected: FAIL\n");
    }

    if (page_free_count() == free_before) {
        uart_puts("[R-OS][SCHED] Deferred reclamation freed all thread stacks (free=");
        uart_put_u64(page_free_count());
        uart_puts(")\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][TEST] FAIL: Thread stack leak detected\n");
    }

    if (all_pass) {
        uart_puts("[R-OS][SCHED] Thread lifecycle tests verified\n");
    } else {
        uart_puts("[R-OS][SCHED] Thread lifecycle tests FAILED\n");
    }

    return all_pass;
}
