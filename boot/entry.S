.section .text.boot
.global _start

_start:
    // Mask interrupts during early initialization.
    msr daifset, #0xf

    // Set the initial stack pointer.
    ldr x0, =__stack_top
    mov sp, x0

    // Clear the kernel BSS section.
    ldr x0, =__bss_start
    ldr x1, =__bss_end

clear_bss:
    cmp x0, x1
    b.hs bss_done

    str xzr, [x0], #8
    b clear_bss

bss_done:
    // Enter the C-level R OS boot routine.
    bl ros_boot_main

halt:
    wfe
    b halt
