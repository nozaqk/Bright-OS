#include "paging.h"

#define PAGE       4096ULL
#define HUGE_PAGE  (2ULL * 1024ULL * 1024ULL)
#define ADDR_MASK  0x000FFFFFFFFFF000ULL
#define ENTRIES    512u
#define KEEP_BITS  (BRIGHT_PTE_WRITE | BRIGHT_PTE_NX | BRIGHT_PTE_PWT | BRIGHT_PTE_PCD | BRIGHT_PTE_USER)

static uint64_t *table_at(const BrightPageTables *t, uint64_t phys)
{
    return (uint64_t *)t->to_ptr(t->cookie, phys);
}

static void zero_table(uint64_t *tbl)
{
    volatile uint64_t *p = tbl;
    unsigned i;

    for (i = 0; i < ENTRIES; i++) {
        p[i] = 0;
    }
}

static unsigned index_at(uint64_t va, unsigned shift)
{
    return (unsigned)((va >> shift) & 0x1FF);
}

/* Returns the child table for tbl[idx], creating it if asked. Refuses to descend through a huge page. */
static int child_table(BrightPageTables *t, uint64_t table_phys, unsigned idx, int create,
                       uint64_t user, uint64_t *child)
{
    uint64_t *tbl = table_at(t, table_phys);
    uint64_t e = tbl[idx];

    if (e & BRIGHT_PTE_PRESENT) {
        if (e & BRIGHT_PTE_HUGE) {
            return BRIGHT_PAGING_EEXISTS;
        }
        if (user && !(e & BRIGHT_PTE_USER)) {
            tbl[idx] = e | BRIGHT_PTE_USER; /* a user path needs U on every level */
        }
        *child = e & ADDR_MASK;
        return BRIGHT_PAGING_OK;
    }
    if (!create) {
        return BRIGHT_PAGING_EUNMAPPED;
    }
    if (t->alloc_frame(t->cookie, child) != 0) {
        return BRIGHT_PAGING_ENOMEM;
    }
    zero_table(table_at(t, *child));
    /* Intermediate entries carry no NX, so leaf entries decide the permissions. */
    tbl[idx] = *child | BRIGHT_PTE_WRITE | BRIGHT_PTE_PRESENT | user;
    t->tables++;
    return BRIGHT_PAGING_OK;
}

static int map_one(BrightPageTables *t, uint64_t va, uint64_t pa, uint64_t flags, int huge)
{
    uint64_t user = flags & BRIGHT_PTE_USER;
    uint64_t pdpt;
    uint64_t pd;
    uint64_t pt;
    uint64_t *tbl;
    int rc;

    rc = child_table(t, t->root_phys, index_at(va, 39), 1, user, &pdpt);
    if (rc != BRIGHT_PAGING_OK) return rc;
    rc = child_table(t, pdpt, index_at(va, 30), 1, user, &pd);
    if (rc != BRIGHT_PAGING_OK) return rc;

    if (huge) {
        tbl = table_at(t, pd);
        if (tbl[index_at(va, 21)] & BRIGHT_PTE_PRESENT) return BRIGHT_PAGING_EEXISTS;
        tbl[index_at(va, 21)] = pa | (flags & KEEP_BITS) | BRIGHT_PTE_PRESENT | BRIGHT_PTE_HUGE;
        return BRIGHT_PAGING_OK;
    }

    rc = child_table(t, pd, index_at(va, 21), 1, user, &pt);
    if (rc != BRIGHT_PAGING_OK) return rc;
    tbl = table_at(t, pt);
    if (tbl[index_at(va, 12)] & BRIGHT_PTE_PRESENT) return BRIGHT_PAGING_EEXISTS;
    tbl[index_at(va, 12)] = pa | (flags & KEEP_BITS) | BRIGHT_PTE_PRESENT;
    return BRIGHT_PAGING_OK;
}

int bright_paging_init(BrightPageTables *t,
                       int (*alloc_frame)(void *cookie, uint64_t *phys),
                       void *(*to_ptr)(void *cookie, uint64_t phys),
                       void *cookie)
{
    t->alloc_frame = alloc_frame;
    t->to_ptr = to_ptr;
    t->cookie = cookie;
    t->tables = 0;
    if (alloc_frame(cookie, &t->root_phys) != 0) {
        return BRIGHT_PAGING_ENOMEM;
    }
    zero_table(table_at(t, t->root_phys));
    t->tables = 1;
    return BRIGHT_PAGING_OK;
}

int bright_paging_map(BrightPageTables *t, uint64_t va, uint64_t pa, uint64_t len, uint64_t flags)
{
    uint64_t off = 0;
    int rc;

    if (((va | pa | len) & (PAGE - 1)) != 0) {
        return BRIGHT_PAGING_EINVAL;
    }
    while (off < len) {
        uint64_t v = va + off;
        uint64_t p = pa + off;
        int huge = ((v | p) & (HUGE_PAGE - 1)) == 0 && (len - off) >= HUGE_PAGE;

        rc = map_one(t, v, p, flags, huge);
        if (rc != BRIGHT_PAGING_OK) {
            return rc;
        }
        off += huge ? HUGE_PAGE : PAGE;
    }
    return BRIGHT_PAGING_OK;
}

int bright_paging_translate(const BrightPageTables *t, uint64_t va, uint64_t *pa, uint64_t *flags)
{
    uint64_t pdpt;
    uint64_t pd;
    uint64_t e;
    uint64_t *tbl;
    int rc;

    rc = child_table((BrightPageTables *)t, t->root_phys, index_at(va, 39), 0, 0, &pdpt);
    if (rc != BRIGHT_PAGING_OK) return rc;
    rc = child_table((BrightPageTables *)t, pdpt, index_at(va, 30), 0, 0, &pd);
    if (rc != BRIGHT_PAGING_OK) return rc;

    tbl = table_at(t, pd);
    e = tbl[index_at(va, 21)];
    if (!(e & BRIGHT_PTE_PRESENT)) {
        return BRIGHT_PAGING_EUNMAPPED;
    }
    if (e & BRIGHT_PTE_HUGE) {
        *pa = (e & ADDR_MASK & ~(HUGE_PAGE - 1)) | (va & (HUGE_PAGE - 1));
        *flags = e & KEEP_BITS;
        return BRIGHT_PAGING_OK;
    }

    rc = child_table((BrightPageTables *)t, pd, index_at(va, 21), 0, 0, &pd);
    if (rc != BRIGHT_PAGING_OK) return rc;
    tbl = table_at(t, pd);
    e = tbl[index_at(va, 12)];
    if (!(e & BRIGHT_PTE_PRESENT)) {
        return BRIGHT_PAGING_EUNMAPPED;
    }
    *pa = (e & ADDR_MASK) | (va & (PAGE - 1));
    *flags = e & KEEP_BITS;
    return BRIGHT_PAGING_OK;
}

static int split_huge(BrightPageTables *t, uint64_t va)
{
    uint64_t pdpt;
    uint64_t pd;
    uint64_t *pdtbl;
    uint64_t *pttbl;
    uint64_t pt;
    uint64_t e;
    uint64_t base;
    uint64_t flags;
    unsigned i;
    int rc;

    rc = child_table(t, t->root_phys, index_at(va, 39), 0, 0, &pdpt);
    if (rc != BRIGHT_PAGING_OK) return rc;
    rc = child_table(t, pdpt, index_at(va, 30), 0, 0, &pd);
    if (rc != BRIGHT_PAGING_OK) return rc;

    pdtbl = table_at(t, pd);
    e = pdtbl[index_at(va, 21)];
    if (!(e & BRIGHT_PTE_PRESENT)) return BRIGHT_PAGING_EUNMAPPED;
    if (!(e & BRIGHT_PTE_HUGE)) return BRIGHT_PAGING_OK; /* already a 4 KiB table */

    if (t->alloc_frame(t->cookie, &pt) != 0) return BRIGHT_PAGING_ENOMEM;
    zero_table(table_at(t, pt));
    pttbl = table_at(t, pt);
    base = e & ADDR_MASK & ~(HUGE_PAGE - 1);
    flags = e & KEEP_BITS;
    for (i = 0; i < ENTRIES; i++) {
        pttbl[i] = (base + (uint64_t)i * PAGE) | flags | BRIGHT_PTE_PRESENT;
    }
    pdtbl[index_at(va, 21)] = pt | BRIGHT_PTE_WRITE | BRIGHT_PTE_PRESENT | (e & BRIGHT_PTE_USER);
    t->tables++;
    return BRIGHT_PAGING_OK;
}

int bright_paging_unmap(BrightPageTables *t, uint64_t va)
{
    uint64_t pdpt;
    uint64_t pd;
    uint64_t pt;
    uint64_t *tbl;
    int rc;

    if ((va & (PAGE - 1)) != 0) return BRIGHT_PAGING_EINVAL;

    rc = split_huge(t, va);
    if (rc != BRIGHT_PAGING_OK) return rc;

    rc = child_table(t, t->root_phys, index_at(va, 39), 0, 0, &pdpt);
    if (rc != BRIGHT_PAGING_OK) return rc;
    rc = child_table(t, pdpt, index_at(va, 30), 0, 0, &pd);
    if (rc != BRIGHT_PAGING_OK) return rc;
    rc = child_table(t, pd, index_at(va, 21), 0, 0, &pt);
    if (rc != BRIGHT_PAGING_OK) return rc;

    tbl = table_at(t, pt);
    if (!(tbl[index_at(va, 12)] & BRIGHT_PTE_PRESENT)) return BRIGHT_PAGING_EUNMAPPED;
    tbl[index_at(va, 12)] = 0;
    return BRIGHT_PAGING_OK;
}
