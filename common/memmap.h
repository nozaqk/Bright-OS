#ifndef BRIGHT_MEMMAP_H
#define BRIGHT_MEMMAP_H

/*
 * Normalized physical memory map shared by Bright Boot (producer) and the
 * Bright Kernel (consumer). Pure C with no libc and no global state, so the
 * same code runs in the UEFI loader, in the kernel, and in host unit tests.
 */

#include <stddef.h>
#include <stdint.h>

#define BRIGHT_PAGE_SIZE         4096ULL
#define BRIGHT_LOW_MEMORY_LIMIT  0x100000ULL /* 1 MiB: always reserved */

/*
 * Range types. Numeric order is restrictiveness order: when ranges overlap,
 * the highest value wins. BRIGHT_MEM_NONE is never emitted.
 */
#define BRIGHT_MEM_NONE          0u
#define BRIGHT_MEM_USABLE        1u /* free for the frame allocator */
#define BRIGHT_MEM_LOADER        2u /* owned by Bright Boot or the kernel image/stack/map */
#define BRIGHT_MEM_ACPI_RECLAIM  3u
#define BRIGHT_MEM_ACPI_NVS      4u
#define BRIGHT_MEM_RESERVED      5u /* firmware, MMIO, runtime services, low memory */
#define BRIGHT_MEM_BAD           6u /* reported defective by firmware */
#define BRIGHT_MEM_TYPE_MAX      BRIGHT_MEM_BAD

typedef struct {
    uint64_t base;      /* page-aligned physical start */
    uint64_t length;    /* page-aligned, non-zero */
    uint32_t type;      /* BRIGHT_MEM_* */
    uint32_t reserved;  /* zero */
} BrightMemRange;

/*
 * Normalize n raw ranges into out.
 *  - Raw ranges may be unsorted, overlapping, unaligned or empty.
 *  - Each range is aligned inward to whole pages.
 *  - [0, 1 MiB) is always reported as reserved.
 *  - Overlaps resolve to the most restrictive type.
 *  - Output is sorted, non-overlapping, and adjacent equal-type ranges are merged.
 * work must hold at least 2*n+2 uint64_t. out_cap must be at least 2*n+2.
 * Returns the number of output ranges, or (size_t)-1 if out_cap is too small.
 * Does not allocate and does not modify in[].
 */
size_t bright_memmap_normalize(const BrightMemRange *in, size_t n,
                               uint64_t *work, BrightMemRange *out, size_t out_cap);

/* Returns 0 if r[0..n) is a valid normalized map, -1 otherwise. n must be >= 1. */
int bright_memmap_validate(const BrightMemRange *r, size_t n);

/* Sum of lengths of BRIGHT_MEM_USABLE ranges. */
uint64_t bright_memmap_usable_bytes(const BrightMemRange *r, size_t n);

#endif
