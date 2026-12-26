#ifndef ROS_USER_MODE_H
#define ROS_USER_MODE_H

#include <stdint.h>

#define USER_OP_WRITE_READ_DATA 0ULL
#define USER_OP_READ_DATA       1ULL
#define USER_OP_READ_ADDR       2ULL
#define USER_OP_WRITE_ADDR      3ULL
#define USER_OP_EXEC_ADDR       4ULL
#define USER_OP_HEAP_STACK_TEST 5ULL

/* Runs EL0 code at entry_va with user_sp. Returns 0 on SVC #0 exit, 1 on EL0 fault. */
int user_mode_run(uint64_t entry_va, uint64_t user_sp,
                  uint64_t op, uint64_t arg1, uint64_t arg2);

/* Called from EL1 lower-EL exception handler to resume the kernel caller of user_mode_run(). */
void user_mode_return_to_kernel(int status) __attribute__((noreturn));

/* Position-independent EL0 test program bounds (copied into user code pages). */
extern const uint8_t el0_test_program_start[];
extern const uint8_t el0_test_program_end[];

uint64_t user_mode_last_result(void);
uint32_t user_mode_last_fault_ec(void);
uint64_t user_mode_last_fault_far(void);
void user_mode_set_last_result(uint64_t val);
void user_mode_set_last_fault(uint32_t ec, uint64_t far);

#endif
