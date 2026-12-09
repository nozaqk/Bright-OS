#ifndef BRIGHT_PAGING_H
#define BRIGHT_PAGING_H

/*
 * x86-64 4-level page table builder (ADR 0003). Pure logic: table memory is
 * reached through callbacks, so the same code runs in the kernel (identity
 * addressing) and in host unit tests (arena). No global state.
 */

#include <stddef.h>
#include <stdint.h>

#define BRIGHT_PTE_PRESENT   (1ULL << 0)
#define BRIGHT_PTE_WRITE     (1ULL << 1)
#define BRIGHT_PTE_PWT       (1ULL << 3)
#define BRIGHT_PTE_PCD       (1ULL << 4)  /* cache disable, for MMIO */
#define BRIGHT_PTE_HUGE      (1ULL << 7)  /* PS: 2 MiB page at the PD level */
#define BRIGHT_PTE_USER      (1ULL << 2)  /* user-accessible; set on every level of a user path */
#define BRIGHT_PTE_NX        (1ULL << 63)

#define BRIGHT_PAGING_OK          0
#define BRIGHT_PAGING_EINVAL    (-1)
#define BRIGHT_PAGING_ENOMEM    (-2)
#define BRIGHT_PAGING_EEXISTS   (-3) /* refuses to remap or to split a huge page */
#define BRIGHT_PAGING_EUNMAPPED (-4)

typedef struct {
    int (*alloc_frame)(void *cookie, uint64_t *phys); /* 0 on success */
    void *(*to_ptr)(void *cookie, uint64_t phys);     /* writable pointer to a table frame */
    void *cookie;
    uint64_t root_phys;   /* PML4 */
    uint64_t tables;      /* tables allocated, including the PML4 */
} BrightPageTables;

int bright_paging_init(BrightPageTables *t,
                       int (*alloc_frame)(void *cookie, uint64_t *phys),
                       void *(*to_ptr)(void *cookie, uint64_t phys),
                       void *cookie);

/*
 * Maps [va, va+len) to [pa, pa+len). All three must be 4 KiB aligned.
 * flags: BRIGHT_PTE_WRITE and/or BRIGHT_PTE_NX. Other bits are ignored.
 * Uses 2 MiB pages where va, pa and the remaining length allow it.
 */
int bright_paging_map(BrightPageTables *t, uint64_t va, uint64_t pa, uint64_t len, uint64_t flags);

/* Software walk. Returns the physical address and the WRITE/NX flags of the mapping. */
int bright_paging_translate(const BrightPageTables *t, uint64_t va, uint64_t *pa, uint64_t *flags);

/*
 * Removes the 4 KiB mapping at va. A 2 MiB page covering va is split into 512
 * 4 KiB pages with the same permissions first. Used for stack guard pages.
 */
int bright_paging_unmap(BrightPageTables *t, uint64_t va);

#endif
