#ifndef BRIGHT_BOOTINFO_H
#define BRIGHT_BOOTINFO_H

/*
 * Bright Boot -> Bright Kernel boot information contract, layout version 2.
 * See docs/interfaces/boot-info-v2.md (layout 1: docs/interfaces/boot-info-v1.md).
 * Shared by boot/ and kernel/. Offsets are fixed because kernel/entry.S reads stack_top.
 */

#include <stdint.h>

#include "memmap.h"

#define BRIGHT_BOOTINFO_MAGIC        0x4252494748544231ULL /* "BRIGHTB1" */
#define BRIGHT_BOOTINFO_LAYOUT       2u
#define BRIGHT_KERNEL_LOAD_ADDR      0x200000ULL /* 2 MiB physical */
#define BRIGHT_KERNEL_STACK_SIZE     16384u
#define BRIGHT_KERNEL_STACK_OFFSET   48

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
} BrightBootInfo;

#endif
