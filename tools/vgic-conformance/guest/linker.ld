ENTRY(_start)

SECTIONS
{
    /* QEMU virt RAM starts at 0x40000000; leave room for DTB at the base */
    . = 0x40100000;
    .text   : { *(.text.start) *(.text*) }
    .rodata : { *(.rodata*) }
    .data   : { *(.data*) }
    .bss    : { *(.bss*) *(COMMON) }
    . = ALIGN(16);
    . += 0x4000;
    _stack_top = .;
}
