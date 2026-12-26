/* R OS — ARM64 EL1 <-> EL0 Transition & Position-Independent EL0 Test Program */

.section .bss
.balign 8
g_kernel_resume_sp:
    .quad 0

.section .text

/*
 * int user_mode_run(uint64_t entry_va, uint64_t user_sp,
 *                   uint64_t op, uint64_t arg1, uint64_t arg2)
 *   x0 = entry_va
 *   x1 = user_sp
 *   x2 = op   (passed to EL0 x0)
 *   x3 = arg1 (passed to EL0 x1)
 *   x4 = arg2 (passed to EL0 x2)
 */
.global user_mode_run
.type user_mode_run, %function
user_mode_run:
    sub sp, sp, #96
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]

    /* Save kernel SP so EL0 SVC/Abort handler returns right back here. */
    adrp x9, g_kernel_resume_sp
    add  x9, x9, :lo12:g_kernel_resume_sp
    mov  x10, sp
    str  x10, [x9]

    /* Program EL0 return context: SPSR_EL1 = 0x3C0 (EL0t, DAIF masked). */
    msr sp_el0, x1
    msr elr_el1, x0
    mov x9, #0x3C0
    msr spsr_el1, x9
    isb

    /* Pass test arguments to EL0 and scrub remaining registers to avoid leaks. */
    mov x0, x2
    mov x1, x3
    mov x2, x4
    mov x3, xzr
    mov x4, xzr
    mov x5, xzr
    mov x6, xzr
    mov x7, xzr
    mov x8, xzr
    mov x9, xzr
    mov x10, xzr
    mov x11, xzr
    mov x12, xzr
    mov x13, xzr
    mov x14, xzr
    mov x15, xzr
    mov x16, xzr
    mov x17, xzr
    mov x18, xzr
    mov x19, xzr
    mov x20, xzr
    mov x21, xzr
    mov x22, xzr
    mov x23, xzr
    mov x24, xzr
    mov x25, xzr
    mov x26, xzr
    mov x27, xzr
    mov x28, xzr
    mov x29, xzr
    mov x30, xzr

    eret
.size user_mode_run, . - user_mode_run

/* void user_mode_return_to_kernel(int status) */
.global user_mode_return_to_kernel
.type user_mode_return_to_kernel, %function
user_mode_return_to_kernel:
    adrp x9, g_kernel_resume_sp
    add  x9, x9, :lo12:g_kernel_resume_sp
    ldr  x10, [x9]
    mov  sp, x10

    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    add sp, sp, #96
    ret
.size user_mode_return_to_kernel, . - user_mode_return_to_kernel

/*
 * Self-contained position-independent EL0 test program copied to USER_CODE_VA (0x400000).
 *   x0 = opcode, x1 = arg1, x2 = arg2
 */
.balign 16
.global el0_test_program_start
el0_test_program_start:
    /* OP 0: write x1 to USER_DATA_VA (0x500000), read back into x0, SVC #0 */
    cmp x0, #0
    b.ne 1f
    movz x9, #0x0050, lsl #16
    str x1, [x9]
    ldr x0, [x9]
    svc #0

1:  /* OP 1: read from USER_DATA_VA (0x500000) into x0, SVC #0 */
    cmp x0, #1
    b.ne 2f
    movz x9, #0x0050, lsl #16
    ldr x0, [x9]
    svc #0

2:  /* OP 2: read from arbitrary address x1 into x0, SVC #0 */
    cmp x0, #2
    b.ne 3f
    ldr x0, [x1]
    svc #0

3:  /* OP 3: write x2 to arbitrary address x1, SVC #0 */
    cmp x0, #3
    b.ne 4f
    str x2, [x1]
    mov x0, xzr
    svc #0

4:  /* OP 4: jump to address x1 (tests UXN execute protection), SVC #0 if unexpected return */
    cmp x0, #4
    b.ne 5f
    br x1

5:  /* OP 5: write/read heap (0x600000) and push/pop user stack, return (heap ^ stack) */
    cmp x0, #5
    b.ne 6f
    movz x9, #0x0060, lsl #16
    str x1, [x9]
    ldr x10, [x9]
    sub sp, sp, #16
    str x1, [sp]
    ldr x11, [sp]
    add sp, sp, #16
    eor x0, x10, x11
    svc #0

6:
    mov x0, #-1
    svc #0
.global el0_test_program_end
el0_test_program_end:
