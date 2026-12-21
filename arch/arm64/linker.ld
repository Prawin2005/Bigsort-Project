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
     * QEMU virt RAM starts at 0x40000000.
     * The initial image is placed above the initial RAM area.
     */
    . = 0x40080000;

    .text : ALIGN(4096)
    {
        KEEP(*(.text.boot))
        *(.text)
        *(.text.*)
    } :text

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

        __stack_bottom = .;
        . += 0x40000;
        __stack_top = .;

        __bss_end = .;
    } :data

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
