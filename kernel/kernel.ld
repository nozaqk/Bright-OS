/* Bright Kernel 0.0.1 linker script. Loaded at 2 MiB by Bright Boot. */

ENTRY(_start)

SECTIONS
{
    . = 0x200000;

    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }

    .rodata : {
        *(.rodata .rodata.*)
    }

    .data : {
        *(.data .data.*)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    }

    /* Bright Boot copies only the file image, so the 0.0.1 kernel must not need .bss. */
    ASSERT(SIZEOF(.bss) == 0, "kernel 0.0.1 must not use .bss")
}
