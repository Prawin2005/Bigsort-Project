OUTPUT_FORMAT(elf64-littleaarch64)
OUTPUT_ARCH(aarch64)

ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    /*
     * QEMU virt RAM starts at 0x40000000 and QEMU 11.2.0 reserves
     * 0x40000000-0x40100000 for the generated DTB.
     * Placed at 0x40200000 to avoid overlapping the DTB ROM region.
     */
    . = 0x40200000;

    __image_start = .;
    __kernel_start = .;

    .text : ALIGN(4096)
    {
        KEEP(*(.text.boot))
        *(.text)
        *(.text.*)

        . = ALIGN(2048);
        KEEP(*(.text.vectors))
    } :text

    __text_end = .;

    .rodata : ALIGN(4096)
    {
        *(.rodata)
        *(.rodata.*)
    } :text

    .data : ALIGN(4096)
    {
        *(.data)
        *(.data.*)
    } :data

    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;

        *(.bss)
        *(.bss.*)
        *(COMMON)

        . = ALIGN(16);

        __bss_end = .;
    } :data

    __kernel_end = ALIGN(4096);

    .stack (NOLOAD) : ALIGN(4096)
    {
        __stack_bottom = .;

        . += 0x40000; /* 256 KiB boot/kernel stack */

        . = ALIGN(4096);

        __stack_top = .;
    } :data

    .exc_stack (NOLOAD) : ALIGN(4096)
    {
        __exc_stack_bottom = .;

        . += 0x10000; /* 64 KiB active EL1 exception stack */

        . = ALIGN(4096);

        __exc_stack_top = .;
    } :data

    .pagetables (NOLOAD) : ALIGN(4096)
    {
        __page_tables_start = .;

        . += 0x4000; /* 16 KiB: L1 + L2(MMIO) + L2(RAM) + 1 spare page */

        . = ALIGN(4096);

        __page_tables_end = .;
    } :data

    __image_end = .;

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
