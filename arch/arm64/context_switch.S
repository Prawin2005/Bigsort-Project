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

/*
 * void coop_to_irq_switch(uint64_t *old_sp, const struct trap_frame *next_tf);
 *   x0 = pointer to outgoing thread's cooperative stack_pointer (or NULL)
 *   x1 = pointer to incoming thread's saved 272-byte trap_frame
 *
 * Saves outgoing callee-saved state in the standard 96-byte cooperative frame,
 * calls scheduler_finish_switch() safely on .exc_stack with IRQs masked, then
 * restores the incoming thread's full EL1h interrupt frame and executes eret.
 */
.balign 4
.global coop_to_irq_switch
.type coop_to_irq_switch, %function
coop_to_irq_switch:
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
    msr daifset, #0x2
    mov x19, x1
    adrp x9, __exc_stack_top
    add  x9, x9, :lo12:__exc_stack_top
    mov  sp, x9
    bl scheduler_finish_switch

    mov x0, x19
    ldp x30, x9, [x0, #240]
    ldr x10,     [x0, #256]
    msr elr_el1,  x9
    msr spsr_el1, x10
    ldp x28, x29, [x0, #224]
    ldp x26, x27, [x0, #208]
    ldp x24, x25, [x0, #192]
    ldp x22, x23, [x0, #176]
    ldp x20, x21, [x0, #160]
    ldp x18, x19, [x0, #144]
    ldp x16, x17, [x0, #128]
    ldp x14, x15, [x0, #112]
    ldp x12, x13, [x0, #96]
    ldp x10, x11, [x0, #80]
    ldp x8,  x9,  [x0, #64]
    ldp x6,  x7,  [x0, #48]
    ldp x4,  x5,  [x0, #32]
    ldp x2,  x3,  [x0, #16]
    ldr x1,       [x0, #264]
    mov sp, x1
    ldp x0, x1,   [x0, #0]
    eret
.size coop_to_irq_switch, . - coop_to_irq_switch

/*
 * uint64_t preempt_sentinel_spin(uint64_t seed, uint64_t iters);
 * Runs a pure CPU-bound loop with ZERO voluntary yields while holding unique
 * sentinels in x19..x28 and live counters in caller-saved x9..x13.
 * Returns count of mismatched registers/counters (0 = full state preserved).
 */
.balign 4
.global preempt_sentinel_spin
.type preempt_sentinel_spin, %function
preempt_sentinel_spin:
    sub sp, sp, #96
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]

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

    mov x13, x1
    mov x9, x1
    mov x10, xzr
    cbz x9, 2f
1:
    add x10, x10, #1
    eor x11, x19, x10
    eor x12, x28, x11
    subs x9, x9, #1
    b.ne 1b
2:
    mov x9, x0
    mov x0, xzr

    cmp x10, x13
    cinc x0, x0, ne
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
    add sp, sp, #96
    ret
.size preempt_sentinel_spin, . - preempt_sentinel_spin
