#include "memmap.h"

#define PAGE_MASK (BRIGHT_PAGE_SIZE - 1)

static uint64_t align_down_page(uint64_t v)
{
    return v & ~PAGE_MASK;
}

/* Aligned [*start, *end) for a raw range. Empty ranges give *start == *end. */
static void aligned_bounds(const BrightMemRange *r, uint64_t *start, uint64_t *end)
{
    uint64_t e;

    if (r->length == 0 || r->base > UINT64_MAX - PAGE_MASK) {
        *start = 0;
        *end = 0;
        return;
    }
    *start = (r->base + PAGE_MASK) & ~PAGE_MASK;
    if (r->base > UINT64_MAX - r->length) {
        e = UINT64_MAX; /* clamp on wrap */
    } else {
        e = r->base + r->length;
    }
    *end = align_down_page(e);
    if (*start > *end) {
        *start = *end;
    }
}

static int type_is_valid(uint32_t t)
{
    return t >= BRIGHT_MEM_USABLE && t <= BRIGHT_MEM_TYPE_MAX;
}

size_t bright_memmap_normalize(const BrightMemRange *in, size_t n,
                               uint64_t *work, BrightMemRange *out, size_t out_cap)
{
    size_t np = 0;
    size_t k;
    size_t i;
    size_t j;
    size_t count = 0;

    if (out_cap < 2 * n + 2) {
        return (size_t)-1;
    }

    /* Collect boundary points: 0, the low-memory limit, and every aligned range edge. */
    work[np++] = 0;
    work[np++] = BRIGHT_LOW_MEMORY_LIMIT;
    for (i = 0; i < n; i++) {
        uint64_t s;
        uint64_t e;

        aligned_bounds(&in[i], &s, &e);
        if (s < e) {
            work[np++] = s;
            work[np++] = e;
        }
    }

    /* Insertion sort (point counts are small: at most 2*n+2). */
    for (i = 1; i < np; i++) {
        uint64_t v = work[i];
        j = i;
        while (j > 0 && work[j - 1] > v) {
            work[j] = work[j - 1];
            j--;
        }
        work[j] = v;
    }

    /* Deduplicate in place. */
    k = 0;
    for (i = 0; i < np; i++) {
        if (k == 0 || work[k - 1] != work[i]) {
            work[k++] = work[i];
        }
    }

    /* Classify each elementary interval [a, b) by its most restrictive cover. */
    for (i = 0; i + 1 < k; i++) {
        uint64_t a = work[i];
        uint64_t b = work[i + 1];
        uint32_t top = BRIGHT_MEM_NONE;

        if (b <= BRIGHT_LOW_MEMORY_LIMIT) {
            top = BRIGHT_MEM_RESERVED;
        }
        for (j = 0; j < n; j++) {
            uint64_t s;
            uint64_t e;
            uint32_t t;

            aligned_bounds(&in[j], &s, &e);
            if (s < e && s <= a && b <= e) {
                t = type_is_valid(in[j].type) ? in[j].type : BRIGHT_MEM_RESERVED;
                if (t > top) {
                    top = t;
                }
            }
        }
        if (top == BRIGHT_MEM_NONE) {
            continue;
        }

        if (count > 0 && out[count - 1].type == top &&
            out[count - 1].base + out[count - 1].length == a) {
            out[count - 1].length += b - a;
        } else {
            out[count].base = a;
            out[count].length = b - a;
            out[count].type = top;
            out[count].reserved = 0;
            count++;
        }
    }

    return count;
}

int bright_memmap_validate(const BrightMemRange *r, size_t n)
{
    uint64_t prev_end = 0;
    size_t i;

    if (n == 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (r[i].length == 0) {
            return -1;
        }
        if ((r[i].base & PAGE_MASK) != 0 || (r[i].length & PAGE_MASK) != 0) {
            return -1;
        }
        if (!type_is_valid(r[i].type)) {
            return -1;
        }
        if (r[i].base > UINT64_MAX - r[i].length) {
            return -1;
        }
        if (i > 0 && r[i].base < prev_end) {
            return -1;
        }
        prev_end = r[i].base + r[i].length;
    }
    return 0;
}

uint64_t bright_memmap_usable_bytes(const BrightMemRange *r, size_t n)
{
    uint64_t total = 0;
    size_t i;

    for (i = 0; i < n; i++) {
        if (r[i].type == BRIGHT_MEM_USABLE) {
            total += r[i].length;
        }
    }
    return total;
}
