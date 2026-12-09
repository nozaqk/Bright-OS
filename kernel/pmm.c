#include "pmm.h"

#define FRAME BRIGHT_PAGE_SIZE

static uint64_t round_up_frame(uint64_t v)
{
    return (v + FRAME - 1) & ~(FRAME - 1);
}

static int bit_get(const uint8_t *bits, uint64_t i)
{
    return (bits[i >> 3] >> (i & 7)) & 1;
}

static void bit_set(uint8_t *bits, uint64_t i)
{
    bits[i >> 3] |= (uint8_t)(1u << (i & 7));
}

static void bit_clear(uint8_t *bits, uint64_t i)
{
    bits[i >> 3] &= (uint8_t)~(1u << (i & 7));
}

/* True if [addr, addr+len) lies entirely inside one usable range. */
static int in_usable(const BrightPmm *p, uint64_t addr, uint64_t len)
{
    size_t i;

    for (i = 0; i < p->range_count; i++) {
        const BrightMemRange *r = &p->ranges[i];
        if (r->type != BRIGHT_MEM_USABLE) {
            continue;
        }
        if (addr >= r->base && len <= r->length && addr - r->base <= r->length - len) {
            return 1;
        }
    }
    return 0;
}

uint64_t bright_pmm_span_frames(const BrightMemRange *r, size_t n)
{
    uint64_t max_end = 0;
    size_t i;

    for (i = 0; i < n; i++) {
        if (r[i].type == BRIGHT_MEM_USABLE && r[i].length != 0) {
            uint64_t e = r[i].base + r[i].length;
            if (e > max_end) {
                max_end = e;
            }
        }
    }
    return max_end / FRAME;
}

uint64_t bright_pmm_bitmap_bytes(const BrightMemRange *r, size_t n)
{
    return (bright_pmm_span_frames(r, n) + 7) / 8;
}

int bright_pmm_pick_bitmap(const BrightMemRange *r, size_t n, uint64_t *out_phys)
{
    uint64_t need = round_up_frame(bright_pmm_bitmap_bytes(r, n));
    size_t i;

    if (need == 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (r[i].type != BRIGHT_MEM_USABLE || r[i].base < BRIGHT_LOW_MEMORY_LIMIT) {
            continue;
        }
        if (r[i].length >= need) {
            *out_phys = r[i].base;
            return 0;
        }
    }
    return -1;
}

int bright_pmm_init(BrightPmm *p, const BrightMemRange *r, size_t n,
                    uint8_t *bits, uint64_t bits_bytes, uint64_t bitmap_phys)
{
    uint64_t span = bright_pmm_span_frames(r, n);
    uint64_t need = (span + 7) / 8;
    uint64_t usable = 0;
    uint64_t i;
    uint64_t f;
    size_t k;

    if (span == 0) {
        return BRIGHT_PMM_EINVAL;
    }
    if (bits_bytes < need) {
        return BRIGHT_PMM_ETOO_SMALL;
    }

    /* Everything starts as not allocatable; usable ranges are then opened. */
    for (i = 0; i < need; i++) {
        bits[i] = 0xFF;
    }
    for (k = 0; k < n; k++) {
        uint64_t first;
        uint64_t count;

        if (r[k].type != BRIGHT_MEM_USABLE) {
            continue;
        }
        first = r[k].base / FRAME;
        count = r[k].length / FRAME;
        for (f = first; f < first + count; f++) {
            bit_clear(bits, f);
        }
        usable += count;
    }

    p->bits = bits;
    p->bits_bytes = bits_bytes;
    p->span_frames = span;
    p->usable_frames = usable;
    p->hint = 0;
    p->bitmap_first_frame = bitmap_phys / FRAME;
    p->bitmap_frames = (bits_bytes + FRAME - 1) / FRAME;
    p->ranges = r;
    p->range_count = n;

    if (!in_usable(p, bitmap_phys, p->bitmap_frames * FRAME)) {
        return BRIGHT_PMM_ENOBITMAP;
    }
    for (f = p->bitmap_first_frame; f < p->bitmap_first_frame + p->bitmap_frames; f++) {
        bit_set(bits, f);
    }
    p->free_frames = usable - p->bitmap_frames;
    return BRIGHT_PMM_OK;
}

int bright_pmm_alloc_frame(BrightPmm *p, uint64_t *out_phys)
{
    uint64_t n = p->span_frames;
    uint64_t i;
    uint64_t scanned;

    if (p->free_frames == 0) {
        return BRIGHT_PMM_ENOMEM;
    }

    i = p->hint;
    for (scanned = 0; scanned < n; scanned++) {
        if (i >= n) {
            i = 0;
        }
        /* Skip whole fully-allocated bytes quickly. */
        if ((i & 7) == 0 && i + 8 <= n && p->bits[i >> 3] == 0xFF) {
            i += 8;
            scanned += 7;
            continue;
        }
        if (!bit_get(p->bits, i)) {
            bit_set(p->bits, i);
            p->free_frames--;
            p->hint = i + 1;
            *out_phys = i * FRAME;
            return BRIGHT_PMM_OK;
        }
        i++;
    }
    /* free_frames said there was space but the scan found none: state is corrupt. */
    return BRIGHT_PMM_ENOMEM;
}

int bright_pmm_alloc_contig(BrightPmm *p, uint64_t n, uint64_t *out_phys)
{
    uint64_t i;
    uint64_t j;
    uint64_t run = 0;
    uint64_t start = 0;

    if (n == 0 || p->free_frames < n) {
        return BRIGHT_PMM_ENOMEM;
    }
    for (i = 0; i < p->span_frames; i++) {
        if (bit_get(p->bits, i)) {
            run = 0;
            continue;
        }
        if (run == 0) {
            start = i;
        }
        run++;
        if (run == n) {
            for (j = start; j < start + n; j++) {
                bit_set(p->bits, j);
            }
            p->free_frames -= n;
            *out_phys = start * FRAME;
            return BRIGHT_PMM_OK;
        }
    }
    return BRIGHT_PMM_ENOMEM;
}

int bright_pmm_free_frame(BrightPmm *p, uint64_t phys)
{
    uint64_t f;

    if ((phys & (FRAME - 1)) != 0) {
        return BRIGHT_PMM_EINVAL;
    }
    f = phys / FRAME;
    if (f >= p->span_frames) {
        return BRIGHT_PMM_ERANGE;
    }
    if (f >= p->bitmap_first_frame && f < p->bitmap_first_frame + p->bitmap_frames) {
        return BRIGHT_PMM_ERESERVED;
    }
    if (!in_usable(p, phys, FRAME)) {
        return BRIGHT_PMM_ERESERVED;
    }
    if (!bit_get(p->bits, f)) {
        return BRIGHT_PMM_EDOUBLE_FREE;
    }
    bit_clear(p->bits, f);
    p->free_frames++;
    if (f < p->hint) {
        p->hint = f;
    }
    return BRIGHT_PMM_OK;
}

void bright_pmm_stats(const BrightPmm *p, BrightPmmStats *s)
{
    s->span_frames = p->span_frames;
    s->usable_frames = p->usable_frames;
    s->free_frames = p->free_frames;
    s->allocated_frames = p->usable_frames - p->free_frames;
}

long bright_pmm_selftest(BrightPmm *p)
{
    uint64_t start_free = p->free_frames;
    uint64_t allocated = 0;
    uint64_t freed = 0;
    uint64_t addr;
    uint64_t f;

    /* The self-test frees every allocated frame it scans, so it must run before anything else allocates. */
    if (start_free != p->usable_frames - p->bitmap_frames) {
        return -1;
    }

    /* Exhaust the allocator. Every result must be a usable, non-bitmap, aligned frame. */
    while (bright_pmm_alloc_frame(p, &addr) == BRIGHT_PMM_OK) {
        if ((addr & (FRAME - 1)) != 0 || !in_usable(p, addr, FRAME)) {
            return -1;
        }
        f = addr / FRAME;
        if (f >= p->bitmap_first_frame && f < p->bitmap_first_frame + p->bitmap_frames) {
            return -1;
        }
        allocated++;
    }
    if (allocated != start_free || p->free_frames != 0) {
        return -1;
    }
    if (bright_pmm_alloc_frame(p, &addr) != BRIGHT_PMM_ENOMEM) {
        return -1;
    }

    /* Free every frame that is allocated now: usable, not bitmap, bit set. */
    for (f = 0; f < p->span_frames; f++) {
        addr = f * FRAME;
        if (f >= p->bitmap_first_frame && f < p->bitmap_first_frame + p->bitmap_frames) {
            continue;
        }
        if (!in_usable(p, addr, FRAME)) {
            continue;
        }
        if (bit_get(p->bits, f)) {
            if (bright_pmm_free_frame(p, addr) != BRIGHT_PMM_OK) {
                return -1;
            }
            freed++;
        }
    }
    if (freed != allocated || p->free_frames != start_free) {
        return -1;
    }
    return (long)allocated;
}
