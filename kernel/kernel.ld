/* Bright Kernel 0.0.3 linker script. Loaded at 2 MiB by Bright Boot.
 * Sections are page-aligned so kmain can give text, rodata and data different permissions. */

ENTRY(_start)

SECTIONS
{
    . = 0x200000;
    __image_start = .;

    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }
    . = ALIGN(4096);
    __text_end = .;

    .rodata : {
        *(.rodata .rodata.*)
    }
    . = ALIGN(4096);
    __rodata_end = .;

    .data : {
        *(.data .data.*)
    }

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    }
    . = ALIGN(4096);
    __image_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }

    /* The kernel must not need .bss: it would be unmapped by the image sections. */
    ASSERT(SIZEOF(.bss) == 0, "kernel 0.0.3 must not use .bss")
}
