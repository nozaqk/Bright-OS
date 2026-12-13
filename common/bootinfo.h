#ifndef BRIGHT_BOOTINFO_H
#define BRIGHT_BOOTINFO_H

/*
 * Bright Boot -> Bright Kernel boot information contract, layout version 4.
 * See docs/interfaces/boot-info-v4.md (layout 3: boot-info-v3.md, layout 2: boot-info-v2.md, layout 1: boot-info-v1.md).
 * Shared by boot/ and kernel/. Offsets are fixed because kernel/entry.S reads stack_top.
 */

#include <stdint.h>

#include "memmap.h"

#define BRIGHT_BOOTINFO_MAGIC        0x4252494748544231ULL /* "BRIGHTB1" */
#define BRIGHT_BOOTINFO_LAYOUT       4u
#define BRIGHT_KERNEL_LOAD_ADDR      0x200000ULL /* 2 MiB physical */
#define BRIGHT_KERNEL_STACK_SIZE     16384u
#define BRIGHT_KERNEL_STACK_OFFSET   48

/* Framebuffer pixel formats (fb_format). Only 32-bit formats are reported. */
#define BRIGHT_FB_NONE               0u
#define BRIGHT_FB_RGB32             1u /* byte order R, G, B, reserved */
#define BRIGHT_FB_BGR32             2u /* byte order B, G, R, reserved */

typedef struct {
    uint64_t magic;               /* offset  0 */
    uint32_t layout;              /* offset  8 */
    uint32_t size;                /* offset 12: sizeof(BrightBootInfo) */
    uint32_t os_major;            /* offset 16 */
    uint32_t os_minor;            /* offset 20 */
    uint32_t os_patch;            /* offset 24 */
    uint32_t reserved0;           /* offset 28 */
    uint64_t kernel_load_addr;    /* offset 32 */
    uint64_t kernel_size;         /* offset 40: bytes read from KERNEL.BIN */
    uint64_t stack_top;           /* offset 48: 16-byte aligned, stack grows down */
    uint64_t mem_total_bytes;     /* offset 56: all memory the firmware reported */
    uint64_t mem_usable_bytes;    /* offset 64: usable ranges in the normalized map */
    uint64_t mem_map_entries;     /* offset 72: raw firmware descriptor count */
    uint64_t ranges_addr;         /* offset 80: physical address of BrightMemRange[] */
    uint32_t ranges_count;        /* offset 88: normalized range count */
    uint32_t range_size;          /* offset 92: sizeof(BrightMemRange) */
    uint64_t fb_base;             /* offset 96: physical address of pixel 0, 0 if none */
    uint64_t fb_size;             /* offset 104: bytes mapped from fb_base */
    uint32_t fb_width;            /* offset 112: pixels */
    uint32_t fb_height;           /* offset 116: pixels */
    uint32_t fb_pitch;            /* offset 120: bytes per scan line */
    uint32_t fb_format;           /* offset 124: BRIGHT_FB_* */
    uint32_t boot_device_kind;    /* offset 128: BRIGHT_BOOTDEV_* (devpath_core.h), 0 if unknown */
    uint32_t boot_pci_dev;        /* offset 132: PCI device of the boot SATA controller */
    uint32_t boot_pci_fn;         /* offset 136: PCI function of the boot SATA controller */
    uint32_t boot_sata_port;      /* offset 140: SATA port the loader booted from */
} BrightBootInfo;

#endif
