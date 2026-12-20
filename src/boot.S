/* R OS — E01 Baseline: Minimal AArch64 Boot Stub for QEMU 'virt' */

.section ".text._start"
.global _start

_start:
    /* Park secondary cores (MPIDR_EL1 affinity bits [1:0] != 0) */
    mrs x0, mpidr_el1
    and x0, x0, #0xFF
    cbnz x0, secondary_park

    /* Set up stack pointer */
    ldr x1, =_stack_top
    mov sp, x1

    /* Clear .bss section */
    ldr x1, =__bss_start
    ldr x2, =__bss_end
bss_clear:
    cmp x1, x2
    b.ge bss_done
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
