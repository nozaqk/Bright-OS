#ifndef BRIGHT_PMM_H
#define BRIGHT_PMM_H

/*
 * Physical memory manager, roadmap stage 3 (ADR 0002).
 * A bitmap allocator over 4 KiB frames. One bit per frame: 1 = not allocatable
 * (allocated, or not usable), 0 = free usable frame. The bitmap itself is
 * stored in a usable range and is never handed out.
 *
 * No global state: the caller owns BrightPmm, so the code runs in the kernel and
 * in host unit tests.
 */

#include <stddef.h>
#include <stdint.h>

#include "../common/memmap.h"

#define BRIGHT_PMM_OK              0
#define BRIGHT_PMM_EINVAL        (-1)
#define BRIGHT_PMM_ENOMEM        (-2)
#define BRIGHT_PMM_ERESERVED     (-3) /* frame is not a free-able usable frame */
#define BRIGHT_PMM_EDOUBLE_FREE  (-4)
#define BRIGHT_PMM_ETOO_SMALL    (-5)
#define BRIGHT_PMM_ERANGE        (-6)
#define BRIGHT_PMM_ENOBITMAP     (-7) /* bitmap storage not inside a usable range */

typedef struct {
    uint8_t *bits;
    uint64_t bits_bytes;
    uint64_t span_frames;        /* frames covered: [0, span_frames) */
    uint64_t usable_frames;      /* frames in usable ranges, including bitmap frames */
    uint64_t free_frames;
    uint64_t hint;               /* next frame to scan from */
    uint64_t bitmap_first_frame;
    uint64_t bitmap_frames;
    const BrightMemRange *ranges;
    size_t range_count;
} BrightPmm;

typedef struct {
    uint64_t span_frames;
    uint64_t usable_frames;
    uint64_t free_frames;
    uint64_t allocated_frames;
} BrightPmmStats;

/* Frames covered by the map: up to the end of the highest usable range. */
uint64_t bright_pmm_span_frames(const BrightMemRange *r, size_t n);

/* Bytes needed for the frame bitmap for this map. */
uint64_t bright_pmm_bitmap_bytes(const BrightMemRange *r, size_t n);

/* Chooses a usable range (at or above 1 MiB) that can hold the bitmap. 0 on success. */
int bright_pmm_pick_bitmap(const BrightMemRange *r, size_t n, uint64_t *out_phys);

/*
 * Initializes p. bits must point to bits_bytes of writable storage that is
 * identity-addressable. bitmap_phys is its physical address and must lie
 * entirely inside a usable range.
 */
int bright_pmm_init(BrightPmm *p, const BrightMemRange *r, size_t n,
                    uint8_t *bits, uint64_t bits_bytes, uint64_t bitmap_phys);

int bright_pmm_alloc_frame(BrightPmm *p, uint64_t *out_phys);

/* Allocates n physically contiguous free frames. Returns the first frame's address. */
int bright_pmm_alloc_contig(BrightPmm *p, uint64_t n, uint64_t *out_phys);
int bright_pmm_free_frame(BrightPmm *p, uint64_t phys);
void bright_pmm_stats(const BrightPmm *p, BrightPmmStats *s);

/*
 * Allocates every free frame, checks exhaustion, then frees them all again.
 * Returns the number of frames exercised, or a negative error.
 */
long bright_pmm_selftest(BrightPmm *p);

#endif
