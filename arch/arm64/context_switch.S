/* R OS — ARM64 Kernel-Thread Cooperative Context Switch
 *
 * void context_switch(uint64_t *old_sp, uint64_t new_sp);
 *   x0 = pointer to current thread's saved stack_pointer field
 *   x1 = target thread's saved stack_pointer value
 *
 * Preserves callee-saved registers x19-x28, x29 (FP), x30 (LR), and SP.
 * Frame size: 12 * 8 = 96 bytes (16-byte aligned per AAPCS64).
 */

.section .text
.balign 4
.global context_switch
.type context_switch, %function
context_switch:
    cbz x0, 1f

    sub sp, sp, #96
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]

    mov x9, sp
    str x9, [x0]

1:
    mov sp, x1

    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    add sp, sp, #96

    ret
.size context_switch, . - context_switch

/*
 * uint64_t switch_with_sentinels(uint64_t seed, uint64_t is_block);
 * Loads unique values (seed + 0..9) into x19..x28, invokes thread_yield()
 * (if is_block == 0) or thread_block() (if is_block != 0), and returns the
 * count of mismatched registers upon resume (0 = all x19..x28 preserved).
 */
.balign 4
.global switch_with_sentinels
.type switch_with_sentinels, %function
switch_with_sentinels:
    sub sp, sp, #112
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]
    str x0,       [sp, #96]

    add x19, x0, #0
    add x20, x0, #1
    add x21, x0, #2
    add x22, x0, #3
    add x23, x0, #4
    add x24, x0, #5
    add x25, x0, #6
    add x26, x0, #7
    add x27, x0, #8
    add x28, x0, #9

    cbnz x1, 2f
    bl thread_yield
    b 3f
2:
    bl thread_block
3:
    ldr x9, [sp, #96]
    mov x0, xzr

    add x10, x9, #0
    cmp x19, x10
    cinc x0, x0, ne
    add x10, x9, #1
    cmp x20, x10
    cinc x0, x0, ne
    add x10, x9, #2
    cmp x21, x10
    cinc x0, x0, ne
    add x10, x9, #3
    cmp x22, x10
    cinc x0, x0, ne
    add x10, x9, #4
    cmp x23, x10
    cinc x0, x0, ne
    add x10, x9, #5
    cmp x24, x10
    cinc x0, x0, ne
    add x10, x9, #6
    cmp x25, x10
    cinc x0, x0, ne
    add x10, x9, #7
    cmp x26, x10
    cinc x0, x0, ne
    add x10, x9, #8
    cmp x27, x10
    cinc x0, x0, ne
    add x10, x9, #9
    cmp x28, x10
    cinc x0, x0, ne

    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x23, x24, [sp, #32]
    ldp x25, x26, [sp, #48]
    ldp x27, x28, [sp, #64]
    ldp x29, x30, [sp, #80]
    add sp, sp, #112
    ret
.size switch_with_sentinels, . - switch_with_sentinels
