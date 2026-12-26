/* R OS — AArch64 EL1 Exception Vector Table (2 KB aligned, 16 slots x 128 bytes) */

.section .text.vectors, "ax"
.balign 2048

.macro ventry target
    b \target
    .balign 128
.endm

.global exception_vectors
.type exception_vectors, %function
exception_vectors:
    /* Current EL with SP0 (0x000 - 0x180) */
    ventry unsup_slot_0    /* 0x000: Synchronous */
    ventry unsup_slot_1    /* 0x080: IRQ */
    ventry unsup_slot_2    /* 0x100: FIQ */
    ventry unsup_slot_3    /* 0x180: SError */

    /* Current EL with SPx (0x200 - 0x380) */
    ventry sync_el1h_entry /* 0x200: Synchronous */
    ventry irq_el1h_entry  /* 0x280: IRQ */
    ventry unsup_slot_6    /* 0x300: FIQ */
    ventry unsup_slot_7    /* 0x380: SError */

    /* Lower EL using AArch64 (0x400 - 0x580) */
    ventry sync_el0_entry  /* 0x400: Synchronous (SVC / EL0 Data & Instruction Aborts) */
    ventry unsup_slot_9    /* 0x480: IRQ */
    ventry unsup_slot_10   /* 0x500: FIQ */
    ventry unsup_slot_11   /* 0x580: SError */

    /* Lower EL using AArch32 (0x600 - 0x780) */
    ventry unsup_slot_12   /* 0x600: Synchronous */
    ventry unsup_slot_13   /* 0x680: IRQ */
    ventry unsup_slot_14   /* 0x700: FIQ */
    ventry unsup_slot_15   /* 0x780: SError */
.size exception_vectors, . - exception_vectors

.section .bss
.balign 8
g_exc_scratch_x1:
    .quad 0

.section .text

/*
 * Pivot SP onto the dedicated 64 KiB .exc_stack unless this exception is
 * already nested on .exc_stack. Allocates the 272-byte trap frame, saves the
 * interrupted SP at [sp, #264], and stores original x0, x1 at [sp, #0].
 * Runs with DAIF masked by hardware on exception entry (single-core EL1h).
 */
.macro enter_exc_stack
    msr  tpidr_el1, x0
    adrp x0, g_exc_scratch_x1
    add  x0, x0, :lo12:g_exc_scratch_x1
    str  x1, [x0]

    mov  x0, sp
    adrp x1, __exc_stack_bottom
    add  x1, x1, :lo12:__exc_stack_bottom
    cmp  x0, x1
    b.lo 1f
    adrp x1, __exc_stack_top
    add  x1, x1, :lo12:__exc_stack_top
    cmp  x0, x1
    b.lo 2f
1:
    adrp x1, __exc_stack_top
    add  x1, x1, :lo12:__exc_stack_top
    mov  sp, x1
2:
    sub  sp, sp, #272
    str  x0, [sp, #264]

    mrs  x0, tpidr_el1
    msr  tpidr_el1, xzr
    adrp x1, g_exc_scratch_x1
    add  x1, x1, :lo12:g_exc_scratch_x1
    ldr  x1, [x1]
    stp  x0, x1, [sp, #0]
.endm

/* Save x2..x30, ELR_EL1, SPSR_EL1 after x0,x1 are already saved at [sp,#0]. */
.macro save_rest_of_frame
    stp x2,  x3,  [sp, #16]
    stp x4,  x5,  [sp, #32]
    stp x6,  x7,  [sp, #48]
    stp x8,  x9,  [sp, #64]
    stp x10, x11, [sp, #80]
    stp x12, x13, [sp, #96]
    stp x14, x15, [sp, #112]
    stp x16, x17, [sp, #128]
    stp x18, x19, [sp, #144]
    stp x20, x21, [sp, #160]
    stp x22, x23, [sp, #176]
    stp x24, x25, [sp, #192]
    stp x26, x27, [sp, #208]
    stp x28, x29, [sp, #224]
    mrs x19, elr_el1
    mrs x20, spsr_el1
    stp x30, x19, [sp, #240]
    str x20,      [sp, #256]
.endm

.macro restore_frame_and_eret
    ldp x30, x19, [sp, #240]
    ldr x20,      [sp, #256]
    msr elr_el1,  x19
    msr spsr_el1, x20
    ldp x28, x29, [sp, #224]
    ldp x26, x27, [sp, #208]
    ldp x24, x25, [sp, #192]
    ldp x22, x23, [sp, #176]
    ldp x20, x21, [sp, #160]
    ldp x18, x19, [sp, #144]
    ldp x16, x17, [sp, #128]
    ldp x14, x15, [sp, #112]
    ldp x12, x13, [sp, #96]
    ldp x10, x11, [sp, #80]
    ldp x8,  x9,  [sp, #64]
    ldp x6,  x7,  [sp, #48]
    ldp x4,  x5,  [sp, #32]
    ldp x2,  x3,  [sp, #16]
    /* Ensure IRQs remain masked while restoring interrupted SP and x0, x1. */
    msr daifset, #0x2
    ldr x1, [sp, #264]
    mov x0, sp
    mov sp, x1
    ldp x0, x1, [x0, #0]
    eret
.endm

.balign 4
sync_el1h_entry:
    enter_exc_stack
    save_rest_of_frame
    mov x0, sp
    bl ros_sync_handler
    restore_frame_and_eret

.balign 4
irq_el1h_entry:
    enter_exc_stack
    save_rest_of_frame
    mov x0, sp
    bl ros_irq_handler
    restore_frame_and_eret

.balign 4
sync_el0_entry:
    enter_exc_stack
    save_rest_of_frame
    mov x0, sp
    bl ros_lower_el_sync_handler
    restore_frame_and_eret

.macro def_unsup_slot id
unsup_slot_\id:
    enter_exc_stack
    mov x1, #\id
    b unsup_common
.endm

def_unsup_slot 0
def_unsup_slot 1
def_unsup_slot 2
def_unsup_slot 3
def_unsup_slot 6
def_unsup_slot 7
def_unsup_slot 9
def_unsup_slot 10
def_unsup_slot 11
def_unsup_slot 12
def_unsup_slot 13
def_unsup_slot 14
def_unsup_slot 15

.balign 4
unsup_common:
    save_rest_of_frame
    mov x0, sp
    bl ros_unsupported_handler
    restore_frame_and_eret
