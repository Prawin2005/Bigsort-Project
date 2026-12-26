/* Linker script for QEMU ARM64 'virt' machine (RAM base 0x40000000; DTB at 0x40000000) */
ENTRY(_start)

SECTIONS
{
    . = 0x40200000;

    .text : ALIGN(4096) {
        KEEP(*(.text._start))
        *(.text*)
    }

    .rodata : ALIGN(4096) {
        *(.rodata*)
    }

    .data : ALIGN(4096) {
        *(.data*)
    }

    .bss : ALIGN(4096) {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }

    . = ALIGN(16);
    . += 0x10000; /* 64 KiB boot stack */
    _stack_top = .;
}
