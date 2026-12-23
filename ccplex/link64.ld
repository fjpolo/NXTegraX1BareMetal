ENTRY(_start64)

SECTIONS
{
    . = 0x80100000;

    .text : ALIGN(16) {
        *(.text.start64)
        *(.text*)
    }

    .rodata : ALIGN(16) {
        *(.rodata*)
    }

    .data : ALIGN(16) {
        *(.data*)
    }

    .bss : ALIGN(16) {
        __bss64_start = .;
        *(.bss*)
        *(COMMON)
        __bss64_end = .;
    }

    . = ALIGN(16);
    _stack64_top = . + 0x40000; /* 256 KiB stack */
}

