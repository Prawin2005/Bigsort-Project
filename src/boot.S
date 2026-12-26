/* R OS — E01 Baseline: Minimal AArch64 Boot Stub for QEMU 'virt' */

.section ".text._start"
.global _start

_start:
    /* Mask interrupts during early startup */
    msr daifset, #0xf

    /* Park secondary cores (MPIDR_EL1 affinity bits [7:0] != 0) */
    mrs x0, mpidr_el1
    and x0, x0, #0xFF
    cbnz x0, secondary_park

    /* Set up 16-byte aligned stack pointer and clear frame pointer */
    ldr x1, =_stack_top
    and x1, x1, #-16
    mov sp, x1
    mov x29, xzr

    /* Clear .bss section (unsigned comparison; __bss_end is 16-byte aligned in link.ld) */
    ldr x1, =__bss_start
    ldr x2, =__bss_end
bss_clear:
    cmp x1, x2
    b.hs bss_done
    str xzr, [x1], #8
    b bss_clear
bss_done:

    /* Jump to C entry point */
    bl kernel_main

secondary_park:
    wfe
    b secondary_park

.global psci_system_off
psci_system_off:
    /* PSCI_0_2_FN_SYSTEM_OFF = 0x84000008 via HVC (QEMU virt default conduit) */
    ldr x0, =0x84000008
    hvc #0
halt_loop:
    wfe
    b halt_loop
