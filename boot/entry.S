.section .text.boot
.global _start
.type _start, %function

_start:

    // Step 1: Mask interrupts during early startup.
    msr daifset, #0xf

    // Step 2: Load the initial stack address.
    ldr x0, =__stack_top

    // Step 3: Align the stack to 16 bytes.
    and x0, x0, #-16

    // Step 4: Initialize the stack pointer.
    mov sp, x0

    // Step 5: Clear the frame pointer.
    mov x29, xzr

    // Step 6: Clear the BSS region.
    ldr x0, =__bss_start
    ldr x1, =__bss_end

clear_bss:

    cmp x0, x1
    b.hs bss_done

    str xzr, [x0], #8
    b clear_bss

bss_done:

    // Step 7: Enter the early C boot routine.
    bl ros_boot_entry_main

halt:

    wfe
    b halt

.size _start, . - _start
