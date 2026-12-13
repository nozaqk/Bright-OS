/*
 * Host unit tests for common/memmap.c and kernel/pmm.c.
 * Built with the host compiler (make unit). Not part of the kernel image.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/memmap.h"
#include "kernel/pmm.h"
#include "kernel/paging.h"
#include "kernel/sched_core.h"
#include "kernel/syscall_core.h"
#include "kernel/ipc_core.h"
#include "kernel/pci_core.h"
#include "kernel/virtio_core.h"
#include "kernel/fs_core.h"
#include "kernel/net_core.h"
#include "kernel/exec_core.h"
#include "kernel/sha256.h"
#include "kernel/bpk_core.h"
#include "kernel/gfx_core.h"
#include "kernel/apps_core.h"
#include "kernel/ai_core.h"
#include "kernel/security_core.h"
#include "kernel/install_core.h"
#include "kernel/ps2_core.h"
#include "kernel/shell_core.h"
#include "kernel/gpt_core.h"
#include "kernel/disk_core.h"
#include "common/devpath_core.h"
#include "common/bootinfo.h"

static int checks;
static int failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            failures++;                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
        }                                                                    \
    } while (0)

#define MIB(x) ((uint64_t)(x) * 1024ULL * 1024ULL)

static BrightMemRange R(uint64_t base, uint64_t length, uint32_t type)
{
    BrightMemRange r;
    r.base = base;
    r.length = length;
    r.type = type;
    r.reserved = 0;
    return r;
}

/* Buffers sized for normalize: work and out need 2*n+2 entries. */
static uint64_t work_buf[64];
static BrightMemRange out_buf[64];

static size_t normalize(const BrightMemRange *in, size_t n)
{
    return bright_memmap_normalize(in, n, work_buf, out_buf, 64);
}

static void test_empty_map(void)
{
    size_t c = normalize(NULL, 0);
    CHECK(c == 1);
    CHECK(out_buf[0].base == 0 && out_buf[0].length == MIB(1));
    CHECK(out_buf[0].type == BRIGHT_MEM_RESERVED);
}

static void test_low_memory_reserved(void)
{
    BrightMemRange in[] = { R(MIB(1), MIB(2), BRIGHT_MEM_USABLE) };
    size_t c = normalize(in, 1);
    CHECK(c == 2);
    CHECK(out_buf[0].type == BRIGHT_MEM_RESERVED && out_buf[0].length == MIB(1));
    CHECK(out_buf[1].type == BRIGHT_MEM_USABLE && out_buf[1].base == MIB(1));
    CHECK(out_buf[1].length == MIB(2));
    CHECK(bright_memmap_validate(out_buf, c) == 0);
}

static void test_overlap_most_restrictive_wins(void)
{
    /* usable [1,4) MiB with reserved [2,3) MiB inside it. */
    BrightMemRange in[] = {
        R(MIB(1), MIB(3), BRIGHT_MEM_USABLE),
        R(MIB(2), MIB(1), BRIGHT_MEM_RESERVED),
    };
    size_t c = normalize(in, 2);
    CHECK(c == 4);
    CHECK(out_buf[1].type == BRIGHT_MEM_USABLE && out_buf[1].base == MIB(1) && out_buf[1].length == MIB(1));
    CHECK(out_buf[2].type == BRIGHT_MEM_RESERVED && out_buf[2].base == MIB(2) && out_buf[2].length == MIB(1));
    CHECK(out_buf[3].type == BRIGHT_MEM_USABLE && out_buf[3].base == MIB(3) && out_buf[3].length == MIB(1));
    CHECK(bright_memmap_validate(out_buf, c) == 0);
}

static void test_bad_beats_usable(void)
{
    BrightMemRange in[] = {
        R(MIB(4), MIB(1), BRIGHT_MEM_USABLE),
        R(MIB(4), MIB(1), BRIGHT_MEM_BAD),
    };
    size_t c = normalize(in, 2);
    CHECK(c == 2);
    CHECK(out_buf[1].type == BRIGHT_MEM_BAD && out_buf[1].base == MIB(4));
}

static void test_unsorted_adjacent_merge(void)
{
    BrightMemRange in[] = {
        R(MIB(2), MIB(1), BRIGHT_MEM_USABLE),
        R(MIB(1), MIB(1), BRIGHT_MEM_USABLE),
    };
    size_t c = normalize(in, 2);
    CHECK(c == 2);
    CHECK(out_buf[1].base == MIB(1) && out_buf[1].length == MIB(2));
}

static void test_unaligned_inward(void)
{
    /* Start rounds up 100 bytes to the next page, end rounds down. */
    BrightMemRange in[] = { R(MIB(1) + 100, MIB(1) + 100, BRIGHT_MEM_USABLE) };
    size_t c = normalize(in, 1);
    CHECK(c == 2);
    CHECK(out_buf[1].base == MIB(1) + 4096);
    CHECK(out_buf[1].base + out_buf[1].length == MIB(2));
}

static void test_zero_length_and_tiny(void)
{
    BrightMemRange in[] = {
        R(MIB(5), 0, BRIGHT_MEM_USABLE),
        R(MIB(6) + 10, 100, BRIGHT_MEM_USABLE), /* smaller than a page: dropped */
    };
    size_t c = normalize(in, 2);
    CHECK(c == 1);
}

static void test_wrap_is_clamped(void)
{
    BrightMemRange in[] = { R(0xFFFFFFFFFFFFF000ULL, 0x2000, BRIGHT_MEM_USABLE) };
    size_t c = normalize(in, 1);
    CHECK(c == 1); /* only the low-memory reserved range survives */
}

static void test_capacity_and_validate(void)
{
    BrightMemRange in[] = { R(MIB(1), MIB(2), BRIGHT_MEM_USABLE) };
    CHECK(bright_memmap_normalize(in, 1, work_buf, out_buf, 3) == (size_t)-1);

    /* Unsorted and overlapping maps must fail validation. */
    BrightMemRange bad[] = { R(MIB(2), MIB(1), BRIGHT_MEM_USABLE), R(MIB(1), MIB(1), BRIGHT_MEM_USABLE) };
    CHECK(bright_memmap_validate(bad, 2) == -1);
    CHECK(bright_memmap_validate(bad, 0) == -1);
    BrightMemRange misaligned[] = { R(MIB(1) + 1, 4096, BRIGHT_MEM_USABLE) };
    CHECK(bright_memmap_validate(misaligned, 1) == -1);
    BrightMemRange badtype[] = { R(MIB(1), 4096, 0) };
    CHECK(bright_memmap_validate(badtype, 1) == -1);
}

static void test_usable_bytes(void)
{
    BrightMemRange in[] = {
        R(0, MIB(1), BRIGHT_MEM_RESERVED),
        R(MIB(1), MIB(4), BRIGHT_MEM_USABLE),
        R(MIB(5), MIB(1), BRIGHT_MEM_LOADER),
    };
    CHECK(bright_memmap_usable_bytes(in, 3) == MIB(4));
}

/* A map used by the PMM tests: usable [1,5) and [6,8) MiB, loader [5,6) MiB, low reserved. */
static BrightMemRange pmm_map[4];

static void build_pmm_map(void)
{
    pmm_map[0] = R(0, MIB(1), BRIGHT_MEM_RESERVED);
    pmm_map[1] = R(MIB(1), MIB(4), BRIGHT_MEM_USABLE);
    pmm_map[2] = R(MIB(5), MIB(1), BRIGHT_MEM_LOADER);
    pmm_map[3] = R(MIB(6), MIB(2), BRIGHT_MEM_USABLE);
}

static int addr_is_usable(uint64_t a)
{
    return (a >= MIB(1) && a < MIB(5)) || (a >= MIB(6) && a < MIB(8));
}

static void test_pick_bitmap(void)
{
    uint64_t phys = 0;
    build_pmm_map();
    CHECK(bright_pmm_span_frames(pmm_map, 4) == 2048);
    CHECK(bright_pmm_bitmap_bytes(pmm_map, 4) == 256);
    CHECK(bright_pmm_pick_bitmap(pmm_map, 4, &phys) == 0);
    CHECK(phys == MIB(1));

    /* Span 600 MiB needs a 20 KiB bitmap, so a single 4 KiB range cannot hold it. */
    BrightMemRange big[] = { R(MIB(1), 4096, BRIGHT_MEM_USABLE), R(MIB(9), MIB(512), BRIGHT_MEM_USABLE) };
    CHECK(bright_pmm_bitmap_bytes(big, 2) > 4096);
    CHECK(bright_pmm_pick_bitmap(big, 2, &phys) == 0 && phys == MIB(9));
    BrightMemRange nofit[] = { R(MIB(1), 4096, BRIGHT_MEM_USABLE), R(MIB(600), 4096, BRIGHT_MEM_USABLE) };
    CHECK(bright_pmm_bitmap_bytes(nofit, 2) > 4096);
    CHECK(bright_pmm_pick_bitmap(nofit, 2, &phys) == -1);
}

static void test_pmm_alloc_all_and_errors(void)
{
    uint8_t bits[256];
    uint8_t *seen = calloc(2048, 1);
    BrightPmm p;
    BrightPmmStats s;
    uint64_t addr;
    uint64_t count = 0;
    uint64_t f;
    int rc;

    build_pmm_map();
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 256, MIB(1)) == BRIGHT_PMM_OK);
    bright_pmm_stats(&p, &s);
    CHECK(s.usable_frames == 1536);
    CHECK(s.free_frames == 1535);      /* bitmap takes one frame */
    CHECK(s.allocated_frames == 1);

    while (bright_pmm_alloc_frame(&p, &addr) == BRIGHT_PMM_OK) {
        f = addr / 4096;
        CHECK(addr % 4096 == 0);
        CHECK(addr_is_usable(addr));
        CHECK(addr != MIB(1));          /* bitmap frame never handed out */
        CHECK(seen[f] == 0);            /* distinct */
        seen[f] = 1;
        count++;
    }
    CHECK(count == 1535);
    CHECK(bright_pmm_alloc_frame(&p, &addr) == BRIGHT_PMM_ENOMEM);

    /* Error paths, now that everything is allocated. */
    CHECK(bright_pmm_free_frame(&p, MIB(1)) == BRIGHT_PMM_ERESERVED);   /* bitmap */
    CHECK(bright_pmm_free_frame(&p, MIB(5)) == BRIGHT_PMM_ERESERVED);   /* loader */
    CHECK(bright_pmm_free_frame(&p, 0) == BRIGHT_PMM_ERESERVED);        /* low memory */
    CHECK(bright_pmm_free_frame(&p, MIB(1) + 1) == BRIGHT_PMM_EINVAL);  /* unaligned */
    CHECK(bright_pmm_free_frame(&p, MIB(16)) == BRIGHT_PMM_ERANGE);     /* beyond span */

    /* Free one allocated frame, then free it again. */
    f = 0;
    while (!seen[f]) f++;
    CHECK(bright_pmm_free_frame(&p, f * 4096) == BRIGHT_PMM_OK);
    CHECK(bright_pmm_free_frame(&p, f * 4096) == BRIGHT_PMM_EDOUBLE_FREE);
    bright_pmm_stats(&p, &s);
    CHECK(s.free_frames == 1);
    CHECK(bright_pmm_alloc_frame(&p, &addr) == BRIGHT_PMM_OK);
    CHECK(addr == f * 4096);            /* reuse after free */

    /* Self-test on a fresh allocator. */
    free(seen);
    memset(bits, 0, sizeof(bits));
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 256, MIB(1)) == BRIGHT_PMM_OK);
    rc = (int)bright_pmm_selftest(&p);
    CHECK(rc == 1535);
    bright_pmm_stats(&p, &s);
    CHECK(s.free_frames == 1535);
}

static void test_pmm_init_errors(void)
{
    uint8_t bits[256];
    BrightPmm p;

    build_pmm_map();
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 100, MIB(1)) == BRIGHT_PMM_ETOO_SMALL);
    /* Bitmap placed in reserved memory is refused. */
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 256, 0) == BRIGHT_PMM_ENOBITMAP);
    /* Bitmap that would spill past the end of its usable range is refused. */
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 256, MIB(5) - 4096 + 8192) == BRIGHT_PMM_ENOBITMAP);
}

/* ---- paging (ADR 0003): arena-backed table memory ---- */

#define ARENA_PAGES 64
#define ARENA_PHYS  0x400000ULL
static uint8_t *arena;
static uint64_t arena_next;

static int arena_alloc(void *cookie, uint64_t *phys)
{
    (void)cookie;
    if (arena_next >= ARENA_PAGES) {
        return -1;
    }
    *phys = ARENA_PHYS + arena_next * 4096ULL;
    arena_next++;
    return 0;
}

static void *arena_to_ptr(void *cookie, uint64_t phys)
{
    (void)cookie;
    if (phys < ARENA_PHYS || phys >= ARENA_PHYS + ARENA_PAGES * 4096ULL) {
        return NULL;
    }
    return arena + (phys - ARENA_PHYS);
}

static void test_paging(void)
{
    BrightPageTables t;
    uint64_t pa = 0;
    uint64_t fl = 0;

    arena = aligned_alloc(4096, ARENA_PAGES * 4096);
    memset(arena, 0, ARENA_PAGES * 4096);
    arena_next = 0;
    CHECK(bright_paging_init(&t, arena_alloc, arena_to_ptr, NULL) == 0);
    CHECK(t.tables == 1);

    /* 2 MiB-aligned, 2 MiB long: one huge page, RX (no WRITE, no NX). */
    CHECK(bright_paging_map(&t, MIB(4), MIB(4), MIB(2), 0) == 0);
    CHECK(bright_paging_translate(&t, MIB(4) + 0x1234, &pa, &fl) == 0);
    CHECK(pa == MIB(4) + 0x1234);
    CHECK((fl & BRIGHT_PTE_WRITE) == 0 && (fl & BRIGHT_PTE_NX) == 0);

    /* Unaligned 3-page region: 4 KiB pages, RW NX. */
    CHECK(bright_paging_map(&t, MIB(10) + 4096, MIB(10) + 4096, 3 * 4096,
                            BRIGHT_PTE_WRITE | BRIGHT_PTE_NX) == 0);
    CHECK(bright_paging_translate(&t, MIB(10) + 4096 * 2 + 8, &pa, &fl) == 0);
    CHECK(pa == MIB(10) + 4096 * 2 + 8);
    CHECK((fl & BRIGHT_PTE_WRITE) != 0 && (fl & BRIGHT_PTE_NX) != 0);

    /* Pages not mapped are reported as unmapped. */
    CHECK(bright_paging_translate(&t, MIB(10), &pa, &fl) == BRIGHT_PAGING_EUNMAPPED);
    CHECK(bright_paging_translate(&t, MIB(10) + 4096 * 4, &pa, &fl) == BRIGHT_PAGING_EUNMAPPED);

    /* Refuse remapping a page and splitting a huge page. */
    CHECK(bright_paging_map(&t, MIB(10) + 4096, MIB(20), 4096, 0) == BRIGHT_PAGING_EEXISTS);
    CHECK(bright_paging_map(&t, MIB(4) + 4096, MIB(4) + 4096, 4096, 0) == BRIGHT_PAGING_EEXISTS);

    /* Misaligned input is refused. */
    CHECK(bright_paging_map(&t, MIB(30) + 1, MIB(30), 4096, 0) == BRIGHT_PAGING_EINVAL);

    /* Running out of table frames is reported, not silently ignored. */
    arena_next = ARENA_PAGES;
    CHECK(bright_paging_map(&t, MIB(512), MIB(512), 4096, 0) == BRIGHT_PAGING_ENOMEM);

    free(arena);
}

static void test_paging_unmap_and_cache_flags(void)
{
    BrightPageTables t;
    uint64_t pa = 0;
    uint64_t fl = 0;

    arena = aligned_alloc(4096, ARENA_PAGES * 4096);
    memset(arena, 0, ARENA_PAGES * 4096);
    arena_next = 0;
    CHECK(bright_paging_init(&t, arena_alloc, arena_to_ptr, NULL) == 0);

    /* Huge page with cache-disable, then unmap one 4 KiB page inside it. */
    CHECK(bright_paging_map(&t, MIB(4), MIB(4), MIB(2),
                            BRIGHT_PTE_WRITE | BRIGHT_PTE_NX | BRIGHT_PTE_PCD) == 0);
    CHECK(bright_paging_translate(&t, MIB(4) + 4096, &pa, &fl) == 0);
    CHECK((fl & BRIGHT_PTE_PCD) != 0 && (fl & BRIGHT_PTE_NX) != 0);

    CHECK(bright_paging_unmap(&t, MIB(4) + 8192) == 0);
    CHECK(bright_paging_translate(&t, MIB(4) + 8192, &pa, &fl) == BRIGHT_PAGING_EUNMAPPED);
    /* Neighbours keep their mapping and permissions after the split. */
    CHECK(bright_paging_translate(&t, MIB(4) + 4096, &pa, &fl) == 0 && pa == MIB(4) + 4096);
    CHECK((fl & BRIGHT_PTE_PCD) != 0);
    CHECK(bright_paging_translate(&t, MIB(4) + 12288, &pa, &fl) == 0 && pa == MIB(4) + 12288);

    /* Unmapping an unmapped page and a misaligned address are refused. */
    CHECK(bright_paging_unmap(&t, MIB(4) + 8192) == BRIGHT_PAGING_EUNMAPPED);
    CHECK(bright_paging_unmap(&t, MIB(4) + 1) == BRIGHT_PAGING_EINVAL);
    free(arena);
}

static void test_pmm_contig(void)
{
    uint8_t bits[256];
    BrightPmm p;
    uint64_t a = 0;
    uint64_t b = 0;
    uint64_t i;
    int ok;

    build_pmm_map();
    CHECK(bright_pmm_init(&p, pmm_map, 4, bits, 256, MIB(1)) == BRIGHT_PMM_OK);

    /* 5 contiguous frames inside [1,5) MiB, skipping the bitmap frame at 1 MiB. */
    CHECK(bright_pmm_alloc_contig(&p, 5, &a) == BRIGHT_PMM_OK);
    CHECK(a == MIB(1) + 4096);
    ok = 1;
    for (i = 0; i < 5; i++) {
        if (!addr_is_usable(a + i * 4096)) ok = 0;
    }
    CHECK(ok);
    CHECK(bright_pmm_alloc_contig(&p, 1, &b) == BRIGHT_PMM_OK && b >= a + 5 * 4096);

    /* No run of 2000 frames exists, so the request fails and nothing is taken. */
    {
        BrightPmmStats before, after;
        bright_pmm_stats(&p, &before);
        CHECK(bright_pmm_alloc_contig(&p, 2000, &a) == BRIGHT_PMM_ENOMEM);
        bright_pmm_stats(&p, &after);
        CHECK(before.free_frames == after.free_frames);
    }
}

static void test_sched_core(void)
{
    struct sched_thread th[4];
    size_t i;
    size_t cur = 0;

    memset(th, 0, sizeof(th));
    for (i = 0; i < 4; i++) th[i].state = SCHED_STATE_READY;

    /* Round-robin: 0 -> 1 -> 2 -> 3 -> 0. */
    cur = sched_core_next(th, 4, cur, 0); CHECK(cur == 1);
    cur = sched_core_next(th, 4, cur, 0); CHECK(cur == 2);
    cur = sched_core_next(th, 4, cur, 0); CHECK(cur == 3);
    cur = sched_core_next(th, 4, cur, 0); CHECK(cur == 0);

    /* Sleeper is skipped until its wake tick, then rejoins the rotation. */
    th[1].state = SCHED_STATE_SLEEPING;
    th[1].wake_tick = 10;
    cur = 0;
    cur = sched_core_next(th, 4, cur, 9); CHECK(cur == 2);
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 3);
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 0);
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 1);
    CHECK(th[1].state == SCHED_STATE_READY);

    /* Exited threads are never chosen. */
    th[2].state = SCHED_STATE_EXITED;
    cur = 1;
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 3);
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 0);
    cur = sched_core_next(th, 4, cur, 10); CHECK(cur == 1);

    /* Only the current thread is READY: it keeps running. */
    th[0].state = SCHED_STATE_EXITED;
    th[1].state = SCHED_STATE_EXITED;
    th[3].state = SCHED_STATE_EXITED;
    cur = 2;
    CHECK(sched_core_next(th, 4, cur, 10) == 2);

    /* Nothing READY: falls back to current. */
    th[2].state = SCHED_STATE_SLEEPING;
    th[2].wake_tick = 1000;
    CHECK(sched_core_next(th, 4, 2, 10) == 2);
}

static void test_user_range(void)
{
    uint64_t lo = 0x400000000000ULL;
    uint64_t hi = lo + 4096;

    CHECK(bright_user_range_ok(lo, 24, lo, hi) == 1);
    CHECK(bright_user_range_ok(lo, 256, lo, hi) == 1);
    CHECK(bright_user_range_ok(hi, 0, lo, hi) == 1);      /* empty range at the end */
    CHECK(bright_user_range_ok(lo + 4080, 24, lo, hi) == 0); /* crosses the end */
    CHECK(bright_user_range_ok(lo - 1, 1, lo, hi) == 0);  /* before the window */
    CHECK(bright_user_range_ok(lo, 257, lo, hi) == 0);    /* longer than SYSCALL_WRITE_MAX */
    CHECK(bright_user_range_ok(UINT64_MAX - 2, 8, lo, hi) == 0); /* wraps around */
    CHECK(bright_user_range_ok(lo, 8, hi, lo) == 0);      /* empty window */
}

static void test_paging_user_bit(void)
{
    BrightPageTables t;
    uint64_t pa = 0;
    uint64_t fl = 0;
    uint64_t va = 1ULL << 46; /* the user region's PML4 slot */
    uint64_t *root;

    arena = aligned_alloc(4096, ARENA_PAGES * 4096);
    memset(arena, 0, ARENA_PAGES * 4096);
    arena_next = 0;
    CHECK(bright_paging_init(&t, arena_alloc, arena_to_ptr, NULL) == 0);

    /* Supervisor mapping: no user bit anywhere on its path. */
    CHECK(bright_paging_map(&t, MIB(50), MIB(50), 4096, BRIGHT_PTE_WRITE | BRIGHT_PTE_NX) == 0);
    CHECK(bright_paging_translate(&t, MIB(50), &pa, &fl) == 0);
    CHECK((fl & BRIGHT_PTE_USER) == 0);

    /* User mapping: read-only code, user bit on the leaf and on the PML4 entry. */
    CHECK(bright_paging_map(&t, va, MIB(60), 4096, BRIGHT_PTE_USER) == 0);
    CHECK(bright_paging_translate(&t, va, &pa, &fl) == 0 && pa == MIB(60));
    CHECK((fl & BRIGHT_PTE_USER) != 0 && (fl & BRIGHT_PTE_WRITE) == 0);
    root = (uint64_t *)(void *)arena_to_ptr(NULL, t.root_phys);
    CHECK((root[(va >> 39) & 0x1FF] & BRIGHT_PTE_USER) != 0);
    CHECK((root[(MIB(50) >> 39) & 0x1FF] & BRIGHT_PTE_USER) == 0);

    free(arena);
}

static void test_ipc_queue(void)
{
    struct ipc_queue q;
    uint8_t m[3] = { 1, 2, 3 };
    uint8_t out[IPC_MSG_MAX];
    uint8_t big[IPC_MSG_MAX + 1];
    uint32_t i;

    memset(&q, 0, sizeof(q));
    CHECK(ipc_queue_pop(&q, out, sizeof(out)) == IPC_Q_EMPTY);
    CHECK(ipc_queue_push(&q, big, sizeof(big)) == IPC_Q_TOO_BIG);

    /* A message too big for the receiver stays queued. */
    CHECK(ipc_queue_push(&q, m, 3) == 0);
    CHECK(ipc_queue_pop(&q, out, 2) == IPC_Q_TOO_BIG);
    CHECK(ipc_queue_pop(&q, out, 3) == 3 && out[0] == 1 && out[2] == 3);
    CHECK(q.count == 0);

    /* Fill to the depth, then one more is refused. */
    for (i = 0; i < IPC_QUEUE_DEPTH; i++) {
        uint8_t tag = (uint8_t)(10 + i);
        CHECK(ipc_queue_push(&q, &tag, 1) == 0);
    }
    CHECK(ipc_queue_push(&q, m, 1) == IPC_Q_FULL);

    /* First in, first out, across the wrap of the ring. */
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 10);
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 11);
    CHECK(ipc_queue_push(&q, m, 1) == 0);
    CHECK(ipc_queue_push(&q, m, 1) == 0);
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 12);
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 13);
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 1);
    CHECK(ipc_queue_pop(&q, out, 1) == 1 && out[0] == 1);
    CHECK(ipc_queue_pop(&q, out, 1) == IPC_Q_EMPTY);
}

static void test_pci_and_virtio_core(void)
{
    struct vring_layout l;

    /* Configuration address: enable bit, bus 0, device 3, function 0, register 0x10. */
    CHECK(pci_config_address(0, 3, 0, 0x10) == 0x80001810u);
    /* Function bits and the low two register bits are masked as the spec requires. */
    CHECK(pci_config_address(0, 0, 7, 0xFF) == 0x800007FCu);
    CHECK(pci_config_address(0, 31, 0, 0) == 0x8000F800u);

    CHECK(pci_bar_is_io(0xC001) == 1 && pci_bar_io_base(0xC001) == 0xC000);
    CHECK(pci_bar_is_io(0xFEBF0000u) == 0);

    /* Virtqueue layout: small queue, one page of descriptors and rings; used ring page-aligned. */
    CHECK(virtio_vring_layout(8, &l) == 0);
    CHECK(l.desc_off == 0 && l.avail_off == 128 && l.used_off == 4096 && l.total == 4166);
    /* Queue of 256: avail ring ends after 4614 bytes, used ring starts at 8192. */
    CHECK(virtio_vring_layout(256, &l) == 0);
    CHECK(l.avail_off == 4096 && l.used_off == 8192 && l.total == 10246);
    /* Invalid sizes are refused. */
    CHECK(virtio_vring_layout(0, &l) == -1);
    CHECK(virtio_vring_layout(3, &l) == -1);
    CHECK(virtio_vring_layout(65536, &l) == -1);
}

static void test_fs_core(void)
{
    struct bfs_super s;
    struct bfs_super t;
    uint8_t img[512];
    struct bfs_extent used[2] = { { 2, 4 }, { 6, 10 } };
    struct bfs_extent e[4];
    uint64_t st = 0;

    /* CRC-32 check value and empty input. */
    CHECK(bfs_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK(bfs_crc32((const uint8_t *)"", 0) == 0);

    /* Sector arithmetic and names. */
    CHECK(bfs_sectors_for(0) == 0 && bfs_sectors_for(1) == 1 && bfs_sectors_for(512) == 1 &&
          bfs_sectors_for(513) == 2);
    CHECK(bfs_name_valid("alpha") && bfs_name_valid("123456789012345"));
    CHECK(!bfs_name_valid("") && !bfs_name_valid("1234567890123456") && !bfs_name_valid("a b") &&
          !bfs_name_valid(NULL));

    /* Superblock round trip. */
    memset(&s, 0, sizeof(s));
    s.generation = 7;
    s.total_sectors = 8192;
    s.count = 2;
    strcpy(s.files[0].name, "alpha");
    s.files[0].size = 600;
    s.files[0].start = 2;
    strcpy(s.files[1].name, "beta");
    s.files[1].size = 10;
    s.files[1].start = 4;
    bfs_super_encode(&s, img);
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_OK);
    CHECK(t.generation == 7 && t.total_sectors == 8192 && t.count == 2);
    CHECK(strcmp(t.files[0].name, "alpha") == 0 && t.files[0].size == 600 && t.files[0].start == 2);
    CHECK(strcmp(t.files[1].name, "beta") == 0 && t.files[1].size == 10 && t.files[1].start == 4);

    /* Rejections: bad magic, bad version, bad CRC, wrong device size. */
    img[0] ^= 1;
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_E_MAGIC);
    img[0] ^= 1;
    img[8] = 2;
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_E_VERSION);
    img[8] = 1;
    img[300] ^= 0x40;
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_E_CRC);
    img[300] ^= 0x40;
    CHECK(bfs_super_decode(img, 4096, &t) == BFS_E_FORMAT);
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_OK);

    /* A valid CRC over bad content is still rejected: extent out of range, overlap. */
    s.files[0].start = 9000;
    bfs_super_encode(&s, img);
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_E_FORMAT);
    s.files[0].start = 2;
    s.files[1].start = 3;
    bfs_super_encode(&s, img);
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_E_FORMAT);

    /* Lookup and used extents (zero-size files take no space). */
    s.files[1].start = 4;
    s.files[1].size = 0;
    bfs_super_encode(&s, img);
    CHECK(bfs_super_decode(img, 8192, &t) == BFS_OK);
    CHECK(bfs_find(&t, "alpha") == 0 && bfs_find(&t, "alph") < 0 && bfs_find(&t, "alphabet") < 0);
    CHECK(bfs_used_extents(&t, e, 4) == 1 && e[0].start == 2 && e[0].end == 4);

    /* First fit: lowest start at or after sector 2 with enough free sectors. */
    CHECK(bfs_find_run(used, 2, 100, 2, &st) == BFS_OK && st == 4);
    CHECK(bfs_find_run(used, 2, 100, 3, &st) == BFS_OK && st == 10);
    CHECK(bfs_find_run(used, 2, 9, 3, &st) == BFS_E_NOSPACE);
    CHECK(bfs_find_run(used, 2, 100, 0, &st) == BFS_E_ARG);
    CHECK(bfs_find_run(NULL, 0, 100, 1, &st) == BFS_OK && st == 2);
}

static void test_net_core(void)
{
    uint8_t f[64];
    uint8_t reply[42];
    uint8_t my_mac[6] = { 0x52, 0x54, 0x00, 0x12, 0x34, 0x56 };
    uint8_t gw_mac[6] = { 0x52, 0x55, 0x0A, 0x00, 0x02, 0x02 };
    uint8_t my_ip[4] = { 10, 0, 2, 15 };
    uint8_t gw[4] = { 10, 0, 2, 2 };
    uint8_t mac[6];
    struct net_arp a;
    struct arp_cache c;
    size_t n;
    int i;

    /* Request layout: broadcast, ethertype, ARP fields, zero target MAC. */
    n = net_build_arp_request(f, sizeof(f), my_mac, my_ip, gw);
    CHECK(n == 42);
    for (i = 0; i < 6; i++) CHECK(f[i] == 0xFF);
    CHECK(memcmp(f + 6, my_mac, 6) == 0);
    CHECK(f[12] == 0x08 && f[13] == 0x06);
    CHECK(f[14] == 0 && f[15] == 1 && f[16] == 0x08 && f[17] == 0 && f[18] == 6 && f[19] == 4);
    CHECK(f[20] == 0 && f[21] == 1);
    CHECK(memcmp(f + 22, my_mac, 6) == 0 && memcmp(f + 28, my_ip, 4) == 0);
    for (i = 32; i < 38; i++) CHECK(f[i] == 0);
    CHECK(memcmp(f + 38, gw, 4) == 0);
    CHECK(net_build_arp_request(f, 41, my_mac, my_ip, gw) == 0);

    /* A reply built by hand parses; malformed variants are rejected. */
    memcpy(reply, my_mac, 6);
    memcpy(reply + 6, gw_mac, 6);
    reply[12] = 0x08; reply[13] = 0x06;
    reply[14] = 0; reply[15] = 1; reply[16] = 0x08; reply[17] = 0; reply[18] = 6; reply[19] = 4;
    reply[20] = 0; reply[21] = 2;
    memcpy(reply + 22, gw_mac, 6);
    memcpy(reply + 28, gw, 4);
    memcpy(reply + 32, my_mac, 6);
    memcpy(reply + 38, my_ip, 4);
    CHECK(net_parse_arp(reply, 42, &a) == 0 && a.op == NET_ARP_OP_REPLY);
    CHECK(memcmp(a.sender_mac, gw_mac, 6) == 0 && memcmp(a.sender_ip, gw, 4) == 0);
    CHECK(memcmp(a.target_ip, my_ip, 4) == 0);
    CHECK(net_parse_arp(reply, 41, &a) == -1);
    reply[13] = 0x00;
    CHECK(net_parse_arp(reply, 42, &a) == -1);
    reply[13] = 0x06;
    reply[15] = 6;
    CHECK(net_parse_arp(reply, 42, &a) == -1);
    reply[15] = 1;
    reply[21] = 3;
    CHECK(net_parse_arp(reply, 42, &a) == -1);
    reply[21] = 2;
    reply[18] = 8;
    CHECK(net_parse_arp(reply, 42, &a) == -1);
    reply[18] = 6;
    CHECK(net_parse_arp(reply, 42, &a) == 0);

    /* Cache: lookup, in-place update, round-robin eviction. */
    arp_cache_init(&c);
    CHECK(arp_cache_get(&c, gw, mac) == -1);
    arp_cache_put(&c, gw, gw_mac);
    CHECK(arp_cache_get(&c, gw, mac) == 0 && memcmp(mac, gw_mac, 6) == 0);
    gw_mac[5] = 0x09;
    arp_cache_put(&c, gw, gw_mac);
    CHECK(arp_cache_get(&c, gw, mac) == 0 && mac[5] == 0x09);
    CHECK(c.next == 1);
    for (i = 1; i <= 4; i++) {
        uint8_t ip[4] = { 10, 0, 2, (uint8_t)(10 + i) };
        arp_cache_put(&c, ip, gw_mac);
    }
    CHECK(arp_cache_get(&c, gw, mac) == -1);           /* the fourth insertion after it wraps round and evicts it */
    {
        uint8_t last[4] = { 10, 0, 2, 14 };
        CHECK(arp_cache_get(&c, last, mac) == 0);
    }
}

static void test_exec_and_listing(void)
{
    uint8_t image[4] = { 0x90, 0x90, 0xEB, 0xFE };
    uint8_t file[32];
    uint8_t bad[32];
    struct brx_info info;
    char line[32];
    size_t n;

    /* Build then parse: header fields round-trip. */
    n = brx_build(file, sizeof(file), image, sizeof(image), 2);
    CHECK(n == 20);
    CHECK(file[0] == 'B' && file[1] == 'R' && file[2] == 'X' && file[3] == '1');
    CHECK(brx_parse(file, n, &info) == 0 && info.entry == 2 && info.image_len == 4);

    /* Rejections: short file, bad magic, reserved bytes, length mismatch, entry outside image. */
    CHECK(brx_parse(file, 15, &info) == -1);
    memcpy(bad, file, n);
    bad[0] = 'X';
    CHECK(brx_parse(bad, n, &info) == -1);
    memcpy(bad, file, n);
    bad[13] = 1;
    CHECK(brx_parse(bad, n, &info) == -1);
    CHECK(brx_parse(file, n - 1, &info) == -1);
    CHECK(brx_parse(file, n + 1, &info) == -1);
    memcpy(bad, file, n);
    bad[4] = 4;                          /* entry == image length */
    CHECK(brx_parse(bad, n, &info) == -1);

    /* Bad images cannot be built. */
    CHECK(brx_build(file, sizeof(file), image, 0, 0) == 0);
    CHECK(brx_build(file, sizeof(file), image, sizeof(image), 4) == 0);
    CHECK(brx_build(file, 10, image, sizeof(image), 0) == 0);

    /* Listing line: "NAME SIZE\n", and no room means no output. */
    n = bfs_format_line("alpha", 23, line, sizeof(line));
    CHECK(n == 9 && memcmp(line, "alpha 23\n", 9) == 0);
    n = bfs_format_line("x", 0, line, sizeof(line));
    CHECK(n == 4 && memcmp(line, "x 0\n", 4) == 0);
    n = bfs_format_line("delta", 4294967295u, line, sizeof(line));
    CHECK(n == 17 && memcmp(line, "delta 4294967295\n", 17) == 0);
    CHECK(bfs_format_line("alpha", 23, line, 8) == 0);
}

static void hex_check(const uint8_t *d, const char *want)
{
    char got[65];
    size_t k;

    for (k = 0; k < 32; k++) {
        static const char hex[] = "0123456789abcdef";
        got[2 * k] = hex[d[k] >> 4];
        got[2 * k + 1] = hex[d[k] & 0xF];
    }
    got[64] = 0;
    CHECK(strcmp(got, want) == 0);
}

static void test_sha256_and_packages(void)
{
    uint8_t d[32];
    uint8_t file[256];
    uint8_t bad[256];
    uint8_t payload[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    struct bpk_file files[2];
    struct bpk_pkg pkg;
    struct bpk_catalog_entry ce;
    char line[128];
    char pkgf[BPK_NAME_FIELD];
    char p[BPK_NAME_FIELD], v[BPK_NAME_FIELD], f[BPK_NAME_FIELD];
    char reg[128];
    size_t pos;
    size_t n;

    /* SHA-256 known-answer tests (FIPS 180-4 examples). */
    sha256((const uint8_t *)"", 0, d);
    hex_check(d, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha256((const uint8_t *)"abc", 3, d);
    hex_check(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    sha256((const uint8_t *)"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, d);
    hex_check(d, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    {
        struct sha256_ctx c;
        sha256_init(&c);
        sha256_update(&c, (const uint8_t *)"ab", 2);
        sha256_update(&c, (const uint8_t *)"c", 1);
        sha256_final(&c, d);
        hex_check(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }

    /* Package names and file names. */
    CHECK(bpk_name_ok("hello") && !bpk_name_ok("") && !bpk_name_ok("a b"));
    CHECK(bpk_package_file("hello", pkgf) == 0 && strcmp(pkgf, "hello.bpk") == 0);
    CHECK(bpk_package_file("elevenchars", pkgf) == 0 && bpk_package_file("twelvechars!", pkgf) == -1);

    /* Build, then parse. */
    files[0].name[0] = 0;
    strcpy(files[0].name, "hello");
    files[0].data = payload;
    files[0].size = 4;
    strcpy(files[1].name, "hello.txt");
    files[1].data = payload + 4;
    files[1].size = 6;
    n = bpk_build(file, sizeof(file), "hello", "1.0", files, 2);
    CHECK(n == 80 + 20 + 4 + 20 + 6);
    CHECK(bpk_parse(file, n, &pkg) == BPK_OK);
    CHECK(strcmp(pkg.name, "hello") == 0 && strcmp(pkg.version, "1.0") == 0 && pkg.count == 2);
    CHECK(strcmp(pkg.files[1].name, "hello.txt") == 0 && pkg.files[1].size == 6);
    CHECK(pkg.files[1].data[0] == 5);

    /* Rejections: payload bit flip (digest), bad magic, bad version, wrong total length, zero files. */
    memcpy(bad, file, n);
    bad[n - 1] ^= 1;
    CHECK(bpk_parse(bad, n, &pkg) == BPK_E_DIGEST);
    memcpy(bad, file, n);
    bad[0] = 'X';
    CHECK(bpk_parse(bad, n, &pkg) == BPK_E_FORMAT);
    memcpy(bad, file, n);
    bad[4] = 2;
    CHECK(bpk_parse(bad, n, &pkg) == BPK_E_FORMAT);
    CHECK(bpk_parse(file, n - 1, &pkg) == BPK_E_FORMAT);
    memcpy(bad, file, n);
    bad[40] = 0;
    CHECK(bpk_parse(bad, n, &pkg) == BPK_E_FORMAT);

    /* Duplicate file names with a correct digest are still rejected by the parser. */
    strcpy(files[1].name, "hello");
    n = bpk_build(file, sizeof(file), "hello", "1.0", files, 2);
    CHECK(n != 0 && bpk_parse(file, n, &pkg) == BPK_E_FORMAT);
    strcpy(files[1].name, "hello.txt");
    n = bpk_build(file, sizeof(file), "hello", "1.0", files, 2);
    CHECK(bpk_build(file, 50, "hello", "1.0", files, 2) == 0);

    /* Catalogue: line round trip, lookup, absent and malformed entries. */
    {
        uint8_t dig[32];
        for (pos = 0; pos < 32; pos++) dig[pos] = (uint8_t)pos;
        n = bpk_catalog_line("hello", "1.0", dig, 130, line, sizeof(line));
        CHECK(n > 0);
        CHECK(bpk_catalog_find(line, n, "hello", &ce) == 0);
        CHECK(strcmp(ce.version, "1.0") == 0 && ce.size == 130 && memcmp(ce.digest, dig, 32) == 0);
        CHECK(bpk_catalog_find(line, n, "other", &ce) == -1);
        CHECK(bpk_catalog_find(line, n - 1, "hello", &ce) == -1);
        {
            char bad_line[128];
            memcpy(bad_line, line, n);
            bad_line[n - 1] = ' ';
            CHECK(bpk_catalog_find(bad_line, n, "hello", &ce) == -1);
        }
    }

    /* Registry: iteration over valid lines, rejection of a malformed line. */
    n = 0;
    {
        size_t m;
        m = bpk_registry_line("hello", "1.0", "hello", reg + n, sizeof(reg) - n);
        n += m;
        m = bpk_registry_line("hello", "1.0", "hello.txt", reg + n, sizeof(reg) - n);
        n += m;
    }
    CHECK(n == strlen("hello 1.0 hello\nhello 1.0 hello.txt\n"));
    pos = 0;
    CHECK(bpk_registry_next(reg, n, &pos, p, v, f) == 1 && strcmp(f, "hello") == 0);
    CHECK(bpk_registry_next(reg, n, &pos, p, v, f) == 1 && strcmp(f, "hello.txt") == 0);
    CHECK(bpk_registry_next(reg, n, &pos, p, v, f) == 0);
    {
        const char *bad = "hello 1.0\n";
        pos = 0;
        CHECK(bpk_registry_next(bad, strlen(bad), &pos, p, v, f) == -1);
    }
}

static struct gfx_rect G(int32_t x, int32_t y, int32_t w, int32_t h)
{
    struct gfx_rect r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

static void test_gfx_core(void)
{
    struct gfx_rect i;
    struct wm_stack s;
    struct wm_stack full;
    uint32_t k;

    /* Intersection: overlap, containment, touching edges, disjoint, empty inputs. */
    i = gfx_rect_intersect(G(0, 0, 10, 10), G(5, 5, 10, 10));
    CHECK(i.x == 5 && i.y == 5 && i.w == 5 && i.h == 5);
    i = gfx_rect_intersect(G(0, 0, 100, 100), G(10, 20, 5, 5));
    CHECK(i.x == 10 && i.y == 20 && i.w == 5 && i.h == 5);
    i = gfx_rect_intersect(G(0, 0, 10, 10), G(10, 0, 5, 5));
    CHECK(i.w == 0 && i.h == 0);
    i = gfx_rect_intersect(G(0, 0, 10, 10), G(20, 20, 5, 5));
    CHECK(i.w == 0 && i.h == 0);
    i = gfx_rect_intersect(G(0, 0, 0, 10), G(0, 0, 10, 10));
    CHECK(i.w == 0 && i.h == 0);
    i = gfx_rect_intersect(G(-5, -5, 10, 10), G(0, 0, 100, 100));
    CHECK(i.x == 0 && i.y == 0 && i.w == 5 && i.h == 5);

    /* Containment is half-open and rejects empty rectangles. */
    CHECK(gfx_rect_contains(G(10, 10, 5, 5), 10, 10) == 1);
    CHECK(gfx_rect_contains(G(10, 10, 5, 5), 14, 14) == 1);
    CHECK(gfx_rect_contains(G(10, 10, 5, 5), 15, 10) == 0);
    CHECK(gfx_rect_contains(G(10, 10, 5, 5), 10, 15) == 0);
    CHECK(gfx_rect_contains(G(10, 10, 5, 5), 9, 10) == 0);
    CHECK(gfx_rect_contains(G(10, 10, 0, 5), 10, 10) == 0);

    /* Colour packing: canonical 0x00RRGGBB in BGR order, byte-swapped for RGB order. */
    CHECK(gfx_color_pack(0x11, 0x22, 0x33, BRIGHT_FB_BGR32) == 0x00112233u);
    CHECK(gfx_color_pack(0x11, 0x22, 0x33, BRIGHT_FB_RGB32) == 0x00332211u);
    CHECK(gfx_color_pack(0xff, 0xff, 0xff, BRIGHT_FB_RGB32) == 0x00ffffffu);
    CHECK(gfx_color_pack(0x11, 0x22, 0x33, BRIGHT_FB_NONE) == 0);
    CHECK(gfx_color_pack(0x11, 0x22, 0x33, 99) == 0);

    /* Window stack: add, hit testing order, raise, remove. */
    wm_init(&s);
    CHECK(wm_top(&s) == 0);
    CHECK(wm_hit(&s, 0, 0) == 0);
    CHECK(wm_add(&s, 0, G(0, 0, 1, 1)) == -1);
    CHECK(wm_add(&s, 1, G(0, 0, 100, 100)) == 0);
    CHECK(wm_add(&s, 2, G(50, 50, 100, 100)) == 0);
    CHECK(wm_add(&s, 2, G(0, 0, 1, 1)) == -1);
    CHECK(wm_top(&s) == 2);
    CHECK(wm_hit(&s, 60, 60) == 2);
    CHECK(wm_hit(&s, 10, 10) == 1);
    CHECK(wm_hit(&s, 200, 200) == 0);
    CHECK(wm_raise(&s, 1) == 0);
    CHECK(wm_top(&s) == 1);
    CHECK(wm_hit(&s, 60, 60) == 1);
    CHECK(wm_raise(&s, 9) == -1);
    CHECK(wm_raise(&s, 1) == 0 && wm_top(&s) == 1 && s.count == 2);
    CHECK(wm_remove(&s, 9) == -1);
    CHECK(wm_remove(&s, 1) == 0);
    CHECK(s.count == 1 && wm_top(&s) == 2);
    CHECK(wm_hit(&s, 10, 10) == 0);

    /* Full stack: capacity enforced, order kept after removal from the middle. */
    wm_init(&full);
    for (k = 1; k <= WM_MAX_WINDOWS; k++) {
        CHECK(wm_add(&full, k, G((int32_t)k, 0, 1, 1)) == 0);
    }
    CHECK(wm_add(&full, 100, G(0, 0, 1, 1)) == -1);
    CHECK(wm_remove(&full, 3) == 0);
    CHECK(full.count == WM_MAX_WINDOWS - 1);
    CHECK(full.win[2].id == 4 && full.win[6].id == WM_MAX_WINDOWS);
    CHECK(wm_add(&full, 100, G(0, 0, 1, 1)) == 0);
    CHECK(wm_top(&full) == 100);
}

static void test_apps_core(void)
{
    char buf[64];
    char cmd[16];
    char arg[40];
    struct app_settings st;
    char out[128];
    size_t n;
    const char *text = "theme=light\nbad line\nhost=bright_os\n=novalue\nkey=\nx=ok\n";

    /* Decimal formatting: zero, large values, truncation. */
    CHECK(fmt_dec(0, buf, sizeof buf) == 1 && strcmp(buf, "0") == 0);
    CHECK(fmt_dec(18446744073709551615ULL, buf, sizeof buf) == 20);
    CHECK(strcmp(buf, "18446744073709551615") == 0);
    CHECK(fmt_dec(12345, buf, 4) == 3 && strcmp(buf, "123") == 0);
    CHECK(fmt_dec(1, buf, 0) == 0);
    CHECK(fmt_copy(buf, 4, "abcdef") == 3 && strcmp(buf, "abc") == 0);

    /* Settings: set, replace, validation, capacity. */
    settings_init(&st);
    CHECK(settings_get(&st, "theme") == NULL);
    CHECK(settings_set(&st, "theme", "light") == 0);
    CHECK(settings_set(&st, "theme", "dark") == 0 && st.count == 1);
    CHECK(strcmp(settings_get(&st, "theme"), "dark") == 0);
    CHECK(settings_set(&st, "Theme", "dark") == -1);
    CHECK(settings_set(&st, "", "dark") == -1);
    CHECK(settings_set(&st, "a b", "dark") == -1);
    CHECK(settings_set(&st, "k", "") == -1);
    CHECK(settings_set(&st, "k", "a b") == -1);
    CHECK(settings_set(&st, "k", "a=b") == -1);
    CHECK(settings_set(&st, "abcdefghijklmnop", "v") == -1);
    CHECK(settings_set(&st, "k", "0123456789012345678901234567890123") == -1);
    CHECK(settings_get(&st, "theme") != NULL && settings_get(&st, "them") == NULL);
    CHECK(settings_get(&st, "themes") == NULL);
    {
        char k[8];
        for (n = 0; n < SETTINGS_MAX - 1; n++) {
            k[0] = 'k';
            k[1] = (char)('a' + n);
            k[2] = '\0';
            CHECK(settings_set(&st, k, "v") == 0);
        }
        CHECK(st.count == SETTINGS_MAX);
        CHECK(settings_set(&st, "one_more", "v") == -1);
        CHECK(settings_set(&st, "ka", "w") == 0 && strcmp(settings_get(&st, "ka"), "w") == 0);
    }

    /* Parsing: malformed lines skipped, valid ones kept. */
    settings_init(&st);
    CHECK(settings_parse(&st, text, strlen(text)) == 3);
    CHECK(strcmp(settings_get(&st, "theme"), "light") == 0);
    CHECK(strcmp(settings_get(&st, "host"), "bright_os") == 0);
    CHECK(strcmp(settings_get(&st, "x"), "ok") == 0);
    CHECK(settings_get(&st, "key") == NULL);
    CHECK(settings_parse(&st, "theme=dark", 11) == 3);
    CHECK(strcmp(settings_get(&st, "theme"), "dark") == 0);

    /* Serialisation round trip, and a too-small buffer is refused. */
    settings_init(&st);
    CHECK(settings_set(&st, "theme", "dark") == 0);
    CHECK(settings_set(&st, "host", "bright") == 0);
    n = settings_serialize(&st, out, sizeof out);
    CHECK(n == strlen("theme=dark\nhost=bright\n") && strcmp(out, "theme=dark\nhost=bright\n") == 0);
    {
        struct app_settings back;
        settings_init(&back);
        CHECK(settings_parse(&back, out, n) == 2);
        CHECK(strcmp(settings_get(&back, "host"), "bright") == 0);
    }
    CHECK(settings_serialize(&st, out, 10) == 0);
    settings_init(&st);
    CHECK(settings_serialize(&st, out, 1) == 0 && out[0] == '\0');

    /* Command splitting. */
    CHECK(term_split("  set  theme dark  ", cmd, sizeof cmd, arg, sizeof arg) == 0);
    CHECK(strcmp(cmd, "set") == 0 && strcmp(arg, "theme dark") == 0);
    CHECK(term_split("ls", cmd, sizeof cmd, arg, sizeof arg) == 0);
    CHECK(strcmp(cmd, "ls") == 0 && arg[0] == '\0');
    CHECK(term_split("   ", cmd, sizeof cmd, arg, sizeof arg) == -1);
    CHECK(term_split("verylongcommandname_x", cmd, 8, arg, sizeof arg) == -1);
    CHECK(term_split("cat abcdefghijklmnop", cmd, sizeof cmd, arg, 8) == -1);

    /* Glyph lookup and bits. */
    CHECK(text_glyph_index(' ') == 0);
    CHECK(text_glyph_index('!') == 1);
    CHECK(text_glyph_index('A') == 33);
    CHECK(text_glyph_index('~') == 94);
    CHECK(text_glyph_index('\n') == text_glyph_index('?'));
    CHECK(text_bit(0x80, 0) == 1 && text_bit(0x80, 1) == 0);
    CHECK(text_bit(0x01, 7) == 1 && text_bit(0x01, 6) == 0);
    CHECK(text_bit(0xff, 8) == 0);
}

static void test_ai_core(void)
{
    struct ai_provider p[AI_MAX_PROVIDERS];
    size_t n;
    size_t idx = 99;
    char out[64];
    char line[96];

    n = ai_default_providers(p, AI_MAX_PROVIDERS);
    CHECK(n == 3);
    CHECK(ai_default_providers(p, 2) == 0);

    /* No grant: denied, whatever the providers. */
    CHECK(ai_route(p, n, 0, AI_CAP_TEXT, 0, &idx) == AI_DENY_PERMISSION);
    CHECK(ai_route(p, n, AI_PERM_QUERY, AI_CAP_TEXT, 1, &idx) == AI_DENY_PERMISSION);
    CHECK(idx == 99);

    /* Local query: only the test provider is available, so it is chosen. */
    CHECK(ai_route(p, n, AI_PERM_QUERY, AI_CAP_TEXT, 0, &idx) == AI_ALLOW && idx == 0);
    CHECK(ai_respond(&p[idx], out, sizeof out) > 0);
    CHECK(strcmp(out, "test provider: no model loaded") == 0);

    /* A LOCAL provider, once available, is preferred over the test provider. */
    p[1].available = 1;
    CHECK(ai_route(p, n, AI_PERM_QUERY, AI_CAP_TEXT, 0, &idx) == AI_ALLOW && idx == 1);
    CHECK(ai_respond(&p[idx], out, sizeof out) == 0);
    p[1].available = 0;

    /* Cloud: needs the permission, and an available CLOUD provider. */
    CHECK(ai_route(p, n, AI_PERM_QUERY | AI_PERM_CLOUD, AI_CAP_TEXT, 1, &idx) == AI_DENY_NO_PROVIDER);
    p[2].available = 1;
    CHECK(ai_route(p, n, AI_PERM_QUERY | AI_PERM_CLOUD, AI_CAP_TEXT, 1, &idx) == AI_ALLOW && idx == 2);
    CHECK(ai_route(p, n, AI_PERM_CLOUD, AI_CAP_TEXT, 0, &idx) == AI_DENY_PERMISSION);
    p[2].available = 0;

    /* Capability mismatch: no provider offers it. */
    CHECK(ai_route(p, n, AI_PERM_QUERY, 2u, 0, &idx) == AI_DENY_NO_PROVIDER);

    /* A cloud provider is never chosen for a local request, even if it is the only one usable. */
    p[2].available = 1;
    p[0].available = 0;
    CHECK(ai_route(p, n, AI_PERM_QUERY | AI_PERM_CLOUD, AI_CAP_TEXT, 0, &idx) == AI_DENY_NO_PROVIDER);
    p[2].available = 0;
    p[0].available = 1;

    CHECK(strcmp(ai_verdict_name(AI_ALLOW), "allow") == 0);
    CHECK(strcmp(ai_verdict_name(AI_DENY_PERMISSION), "deny-permission") == 0);
    CHECK(strcmp(ai_verdict_name(AI_DENY_NO_PROVIDER), "deny-no-provider") == 0);

    /* Audit lines: full, provider absent, too small. */
    CHECK(ai_audit_line("terminal", "query", AI_ALLOW, "local-test", line, sizeof line) ==
          strlen("terminal query allow local-test\n"));
    CHECK(strcmp(line, "terminal query allow local-test\n") == 0);
    CHECK(ai_audit_line("terminal", "cloud", AI_DENY_PERMISSION, NULL, line, sizeof line) > 0);
    CHECK(strcmp(line, "terminal cloud deny-permission -\n") == 0);
    CHECK(ai_audit_line("terminal", "query", AI_ALLOW, "local-test", line, 10) == 0);
    CHECK(ai_audit_line("a", "b", AI_ALLOW, NULL, line, 0) == 0);
    CHECK(ai_respond(&p[0], out, 5) == 0);
}

static void test_security_core(void)
{
    struct sec_policy p;
    int c = 99;

    /* Policy: add, duplicate, full, invalid names, default deny. */
    sec_policy_init(&p);
    CHECK(sec_policy_add(&p, "terminal", SEC_OP_FS_READ | SEC_OP_AI_QUERY) == 0);
    CHECK(sec_policy_add(&p, "terminal", SEC_OP_FS_READ) == -1);
    CHECK(sec_policy_add(&p, "", SEC_OP_FS_READ) == -1);
    CHECK(sec_policy_add(&p, "sixteen_chars_xx", SEC_OP_FS_READ) == -1);
    CHECK(sec_policy_add(&p, "fifteen_chars_x", SEC_OP_FS_READ) == 0);
    CHECK(sec_allowed(&p, "terminal", SEC_OP_FS_READ) == 1);
    CHECK(sec_allowed(&p, "terminal", SEC_OP_AI_QUERY) == 1);
    CHECK(sec_allowed(&p, "terminal", SEC_OP_FS_READ | SEC_OP_FS_WRITE) == 0);
    CHECK(sec_allowed(&p, "terminal", SEC_OP_AI_CLOUD) == 0);
    CHECK(sec_allowed(&p, "terminal", 0) == 0);
    CHECK(sec_allowed(&p, "unknown", SEC_OP_FS_READ) == 0);
    CHECK(sec_allowed(&p, "terminal_x", SEC_OP_FS_READ) == 0);
    {
        char name[8];
        size_t k;
        for (k = 2; k < SEC_MAX_SUBJECTS; k++) {
            name[0] = 's';
            name[1] = (char)('a' + k);
            name[2] = '\0';
            CHECK(sec_policy_add(&p, name, 0) == 0);
        }
        CHECK(p.n == SEC_MAX_SUBJECTS);
        CHECK(sec_policy_add(&p, "extra", 0) == -1);
    }

    /* Version comparison: numeric, not lexical; missing parts are zero. */
    CHECK(sec_version_cmp("1.10", "1.9", &c) == 0 && c == 1);
    CHECK(sec_version_cmp("1.9", "1.10", &c) == 0 && c == -1);
    CHECK(sec_version_cmp("1.0", "1", &c) == 0 && c == 0);
    CHECK(sec_version_cmp("0.0.15", "0.0.14", &c) == 0 && c == 1);
    CHECK(sec_version_cmp("2", "1.9.9", &c) == 0 && c == 1);
    CHECK(sec_version_cmp("1..2", "1", &c) == -1);
    CHECK(sec_version_cmp("", "1", &c) == -1);
    CHECK(sec_version_cmp("1.a", "1", &c) == -1);
    CHECK(sec_version_cmp("1.", "1", &c) == -1);
    CHECK(sec_version_cmp("1.2.3.4.5.6.7.8.9", "1", &c) == -1);
    CHECK(sec_version_cmp("1234567890", "1", &c) == -1);
    CHECK(sec_version_cmp("1.2.3.4.5.6.7.8", "1.2.3.4.5.6.7.8", &c) == 0 && c == 0);

    /* Newer: rollback and equal versions refused; no installed version accepts any valid one. */
    CHECK(sec_version_newer("1.1", "1.0") == 1);
    CHECK(sec_version_newer("1.0", "1.0") == 0);
    CHECK(sec_version_newer("1.0", "1.1") == 0);
    CHECK(sec_version_newer("1.0", NULL) == 1);
    CHECK(sec_version_newer("1.0", "") == 1);
    CHECK(sec_version_newer("bad", NULL) == 0);
    CHECK(sec_version_newer("1.0", "bad") == 0);

    /* Install decision: order of checks and each denial. */
    sec_policy_init(&p);
    CHECK(sec_policy_add(&p, "installer", SEC_OP_PKG_INSTALL | SEC_OP_PKG_UNSIGNED) == 0);
    CHECK(sec_policy_add(&p, "signed_only", SEC_OP_PKG_INSTALL) == 0);
    CHECK(sec_policy_add(&p, "reader", SEC_OP_FS_READ) == 0);
    CHECK(sec_install_decision(&p, "installer", NULL, "1.0", 1, 0) == SEC_ALLOW);
    CHECK(sec_install_decision(&p, "installer", "1.0", "1.1", 1, 0) == SEC_ALLOW);
    CHECK(sec_install_decision(&p, "installer", "1.1", "1.0", 1, 0) == SEC_DENY_VERSION);
    CHECK(sec_install_decision(&p, "installer", "1.0", "1.0", 1, 0) == SEC_DENY_VERSION);
    CHECK(sec_install_decision(&p, "installer", NULL, "1.0", 0, 0) == SEC_DENY_DIGEST);
    CHECK(sec_install_decision(&p, "reader", NULL, "1.0", 1, 0) == SEC_DENY_PERMISSION);
    CHECK(sec_install_decision(&p, "nobody", NULL, "1.0", 1, 0) == SEC_DENY_PERMISSION);
    CHECK(sec_install_decision(&p, "signed_only", NULL, "1.0", 1, 0) == SEC_DENY_TRUST);
    CHECK(sec_install_decision(&p, "signed_only", NULL, "1.0", 1, 1) == SEC_ALLOW);
    /* Digest is checked before version, and permission before both. */
    CHECK(sec_install_decision(&p, "reader", "2.0", "1.0", 0, 0) == SEC_DENY_PERMISSION);
    CHECK(sec_install_decision(&p, "installer", "2.0", "1.0", 0, 0) == SEC_DENY_DIGEST);
    CHECK(strcmp(sec_decision_name(SEC_DENY_TRUST), "deny-trust") == 0);
    CHECK(strcmp(sec_decision_name(SEC_ALLOW), "allow") == 0);
    CHECK(strcmp(sec_decision_name(SEC_DENY_DIGEST), "deny-digest") == 0);
    CHECK(strcmp(sec_decision_name(SEC_DENY_VERSION), "deny-version") == 0);
    CHECK(strcmp(sec_decision_name(SEC_DENY_PERMISSION), "deny-permission") == 0);
}

static void test_install_core(void)
{
    struct sys_record r;
    char buf[256];
    size_t n;
    const char *fresh = "state=fresh\nversion=0.0.17\n";
    const char *ready = "state=ready\nversion=0.0.17\n";
    const char *staged = "state=staged\nversion=0.0.17\nprevious=0.0.16\ncandidate=0.0.18\ntrials=2\n";

    /* Parsing: valid states, then rejections. */
    CHECK(sys_record_parse(&r, fresh, strlen(fresh)) == 0 && r.state == SYS_STATE_FRESH);
    CHECK(strcmp(r.version, "0.0.17") == 0 && r.candidate[0] == '\0');
    CHECK(sys_record_parse(&r, ready, strlen(ready)) == 0 && r.state == SYS_STATE_READY);
    CHECK(sys_record_parse(&r, staged, strlen(staged)) == 0 && r.state == SYS_STATE_STAGED);
    CHECK(strcmp(r.previous, "0.0.16") == 0 && strcmp(r.candidate, "0.0.18") == 0 && r.trials == 2);
    CHECK(sys_record_parse(&r, "state=ready\n\nversion=1\n", 23) == 0);
    CHECK(sys_record_parse(&r, "version=0.0.17\n", 15) == -1);
    CHECK(sys_record_parse(&r, "state=ready\n", 12) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=\n", 21) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\nstate=fresh\n", 33) == -1);
    CHECK(sys_record_parse(&r, "state=bogus\nversion=1\n", 22) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\nextra=x\n", 30) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\nversion=2\n", 32) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\ntrials=x\n", 31) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\nnoequals\n", 31) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=0123456789abcdef\n", 37) == -1);
    CHECK(sys_record_parse(&r, "state=staged\nversion=1\nprevious=0\n", 34) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\ncandidate=2\n", 34) == -1);
    CHECK(sys_record_parse(&r, "state=ready\nversion=1\nprevious=0\ncandidate=\n", 40) == -1);

    /* Serialisation round trip, and a small buffer is refused. */
    sys_record_fresh(&r, "0.0.17");
    n = sys_record_serialize(&r, buf, sizeof buf);
    CHECK(n == strlen(fresh) && strcmp(buf, fresh) == 0);
    CHECK(sys_record_parse(&r, staged, strlen(staged)) == 0);
    n = sys_record_serialize(&r, buf, sizeof buf);
    CHECK(n == strlen(staged) && strcmp(buf, staged) == 0);
    CHECK(sys_record_serialize(&r, buf, 10) == 0);
    CHECK(sys_record_serialize(&r, buf, 0) == 0);
    {
        struct sys_record back;
        CHECK(sys_record_parse(&back, buf, n) == 0 && back.trials == 2);
    }

    /* Boot plan. */
    sys_record_fresh(&r, "0.0.17");
    CHECK(sys_plan_boot(&r, 0, 0) == SYS_ACT_INSTALL);
    CHECK(sys_plan_boot(&r, 1, 0) == SYS_ACT_RECOVERY);
    CHECK(sys_plan_boot(&r, 1, 1) == SYS_ACT_FIRST_BOOT);
    r.state = SYS_STATE_READY;
    CHECK(sys_plan_boot(&r, 1, 1) == SYS_ACT_READY);
    CHECK(sys_stage(&r, "0.0.18", 1) == 0);
    CHECK(sys_plan_boot(&r, 1, 1) == SYS_ACT_TRIAL);
    CHECK(sys_trial(&r) == 1 && sys_trial(&r) == 2 && sys_trial(&r) == 3);
    CHECK(sys_plan_boot(&r, 1, 1) == SYS_ACT_ROLLBACK);

    /* Staging: only newer, digest-verified, and only when nothing is staged. */
    sys_record_fresh(&r, "0.0.17");
    r.state = SYS_STATE_READY;
    CHECK(sys_stage(&r, "0.0.17", 1) == -1);
    CHECK(sys_stage(&r, "0.0.16", 1) == -1);
    CHECK(sys_stage(&r, "0.0.18", 0) == -1);
    CHECK(sys_stage(&r, "bad", 1) == -1);
    CHECK(sys_stage(&r, "", 1) == -1);
    CHECK(sys_stage(&r, "0.0.18", 1) == 0);
    CHECK(sys_stage(&r, "0.0.19", 1) == -1);
    CHECK(strcmp(r.previous, "0.0.17") == 0);

    /* Commit makes the candidate the release; rollback returns to the previous one. */
    CHECK(sys_commit(&r) == 0 && r.state == SYS_STATE_READY);
    CHECK(strcmp(r.version, "0.0.18") == 0 && r.candidate[0] == '\0');
    CHECK(sys_commit(&r) == -1 && sys_rollback(&r) == -1);
    CHECK(sys_stage(&r, "0.0.19", 1) == 0);
    CHECK(sys_rollback(&r) == 0 && r.state == SYS_STATE_READY && r.trials == 0);
    CHECK(strcmp(r.version, "0.0.18") == 0 && r.candidate[0] == '\0');

    CHECK(strcmp(sys_action_name(SYS_ACT_ROLLBACK), "rollback") == 0);
    CHECK(strcmp(sys_action_name(SYS_ACT_INSTALL), "install") == 0);
    CHECK(strcmp(sys_action_name(SYS_ACT_RECOVERY), "recovery") == 0);
    CHECK(strcmp(sys_action_name(SYS_ACT_FIRST_BOOT), "first-boot") == 0);
    CHECK(strcmp(sys_action_name(SYS_ACT_READY), "ready") == 0);
    CHECK(strcmp(sys_action_name(SYS_ACT_TRIAL), "trial") == 0);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void put64(uint8_t *p, uint64_t v)
{
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

/* Builds a valid primary header in sector (LBA 1) for a 128-entry table at LBA 2. */
static void build_gpt_header(uint8_t *s, uint32_t entries_crc)
{
    memset(s, 0, GPT_SECTOR);
    memcpy(s, "EFI PART", 8);
    put32(s + 8, 0x00010000u);
    put32(s + 12, 92u);
    put64(s + 24, 1u);
    put64(s + 32, 8191u);
    put64(s + 40, 34u);
    put64(s + 48, 8158u);
    put64(s + 72, 2u);
    put32(s + 80, 128u);
    put32(s + 84, 128u);
    put32(s + 88, entries_crc);
    put32(s + 16, gpt_crc32(s, 92));
}

static void put_entry(uint8_t *e, uint64_t first, uint64_t last, const char *name)
{
    size_t i;

    memset(e, 0, 128);
    e[0] = 0x42;
    put64(e + 32, first);
    put64(e + 40, last);
    for (i = 0; name[i] != '\0'; i++) {
        e[56 + 2 * i] = (uint8_t)name[i];
    }
}

static void test_gpt_core(void)
{
    static const uint8_t check[] = "123456789";
    uint8_t sec[GPT_SECTOR];
    uint8_t ents[128 * 128];
    struct gpt_header h;
    struct gpt_part parts[4];
    size_t n = 0;

    /* CRC-32 check value for "123456789" is 0xCBF43926. */
    CHECK(gpt_crc32(check, 9) == 0xCBF43926u);
    CHECK(gpt_crc32(check, 0) == 0);

    /* Entries: one used partition named BRIGHT-TEST, the rest empty. */
    memset(ents, 0, sizeof ents);
    put_entry(ents, 2048, 4095, "BRIGHT-TEST");
    put_entry(ents + 128, 4096, 4200, "other");
    build_gpt_header(sec, gpt_crc32(ents, sizeof ents));
    CHECK(gpt_header_parse(sec, &h) == 0);
    CHECK(h.my_lba == 1 && h.alt_lba == 8191 && h.entries_lba == 2);
    CHECK(h.entries_count == 128 && h.entry_size == 128);
    CHECK(gpt_entries_verify(&h, ents, sizeof ents) == 0);
    CHECK(gpt_entries_verify(&h, ents, sizeof ents - 1) == -1);
    ents[300] ^= 1;
    CHECK(gpt_entries_verify(&h, ents, sizeof ents) == -1);
    ents[300] ^= 1;

    /* Header damage: a flipped byte in the header fails the header CRC. */
    sec[60] ^= 0x10;
    CHECK(gpt_header_parse(sec, &h) == -1);
    sec[60] ^= 0x10;
    sec[0] = 'X';
    CHECK(gpt_header_parse(sec, &h) == -1);
    sec[0] = 'E';
    /* A header whose geometry is out of range is refused even with a correct CRC. */
    put32(sec + 80, 129u);
    put32(sec + 16, 0);
    put32(sec + 16, gpt_crc32(sec, 92));
    CHECK(gpt_header_parse(sec, &h) == -1);

    /* Entries parse: used entries carry their range and name; empty ones are skipped. */
    build_gpt_header(sec, gpt_crc32(ents, sizeof ents));
    CHECK(gpt_header_parse(sec, &h) == 0);
    CHECK(gpt_entry_parse(ents, 128, &parts[0]) == 1);
    CHECK(parts[0].first == 2048 && parts[0].last == 4095);
    CHECK(strcmp(parts[0].name, "BRIGHT-TEST") == 0);
    CHECK(gpt_entry_parse(ents + 256, 128, &parts[1]) == 0);
    CHECK(gpt_entry_parse(ents + 128, 128, &parts[1]) == 1);
    CHECK(strcmp(parts[1].name, "other") == 0);
    n = 2;

    /* Write gate: only ranges fully inside BRIGHT-TEST may be written. */
    CHECK(gpt_write_allowed(parts, n, 2048, 1) == 1);
    CHECK(gpt_write_allowed(parts, n, 2049, 10) == 1);
    CHECK(gpt_write_allowed(parts, n, 4095, 1) == 1);
    CHECK(gpt_write_allowed(parts, n, 4095, 2) == 0);
    CHECK(gpt_write_allowed(parts, n, 0, 1) == 0);
    CHECK(gpt_write_allowed(parts, n, 33, 1) == 0);
    CHECK(gpt_write_allowed(parts, n, 2047, 2) == 0);
    CHECK(gpt_write_allowed(parts, n, 4096, 1) == 0);
    CHECK(gpt_write_allowed(parts, n, 2048, 0) == 0);
    CHECK(gpt_write_allowed(parts, n, UINT64_MAX, 2) == 0);
    CHECK(gpt_write_allowed(parts + 1, 1, 4096, 1) == 0);
}

static void test_disk_install_core(void)
{
    char phrase[DISK_PHRASE_MAX];
    struct gpt_spec specs[2];
    uint8_t mbr[GPT_SECTOR], pri[GPT_SECTOR], bak[GPT_SECTOR];
    uint8_t ents[GPT_MAX_ENTRIES * GPT_ENTRY_MIN];
    struct gpt_header hp, hb;
    struct gpt_part part;
    uint64_t sectors = 8192;
    size_t len;

    /* The phrase names the model and the sector count. */
    len = disk_install_phrase(0, "QEMU HARDDISK", sectors, phrase, sizeof phrase);
    CHECK(len == strlen("erase disk 0 QEMU HARDDISK 8192"));
    CHECK(strcmp(phrase, "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_install_phrase(3, "X", 0, phrase, sizeof phrase) > 0 && strcmp(phrase, "erase disk 3 X 0") == 0);
    CHECK(disk_install_phrase(0, "QEMU HARDDISK", sectors, phrase, 10) == 0);

    /* Confirmation: exact phrase, ignoring case and outer spaces; anything else refused. */
    CHECK(disk_confirm_matches("erase disk 0 QEMU HARDDISK 8192", "erase disk 0 QEMU HARDDISK 8192") == 1);
    CHECK(disk_confirm_matches("  ERASE disk 0 qemu harddisk 8192 ", "erase disk 0 QEMU HARDDISK 8192") == 1);
    CHECK(disk_confirm_matches("erase disk 1 QEMU HARDDISK 8192", "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_confirm_matches("erase disk 0 QEMU HARDDISK 8191", "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_confirm_matches("erase disk 0 QEMU  HARDDISK 8192", "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_confirm_matches("", "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_confirm_matches("erase", "erase disk 0 QEMU HARDDISK 8192") == 0);
    CHECK(disk_confirm_matches("erase disk 0 QEMU HARDDISK 8192 now", "erase disk 0 QEMU HARDDISK 8192") == 0);

    /* Plan: ESP at 2048..4095, volume from 4096 to the last usable sector. */
    CHECK(disk_plan(8191, specs) == -1);
    CHECK(disk_plan(sectors, specs) == 0);
    CHECK(specs[0].first == 2048 && specs[0].last == 4095 && strcmp(specs[0].name, "BRIGHT-ESP") == 0);
    CHECK(specs[1].first == 4096 && specs[1].last == 8158 && strcmp(specs[1].name, "BRIGHT-VOL") == 0);

    /* Write gate: only the table regions and the volume marker sector. */
    CHECK(disk_install_write_allowed(sectors, 0) == 1);
    CHECK(disk_install_write_allowed(sectors, 1) == 1);
    CHECK(disk_install_write_allowed(sectors, 2) == 1);
    CHECK(disk_install_write_allowed(sectors, 33) == 1);
    CHECK(disk_install_write_allowed(sectors, 34) == 0);
    CHECK(disk_install_write_allowed(sectors, 2048) == 0);
    CHECK(disk_install_write_allowed(sectors, 4096) == 1);
    CHECK(disk_install_write_allowed(sectors, 4097) == 0);
    CHECK(disk_install_write_allowed(sectors, sectors - 33) == 1);
    CHECK(disk_install_write_allowed(sectors, sectors - 34) == 0);
    CHECK(disk_install_write_allowed(sectors, sectors - 1) == 1);
    CHECK(disk_install_write_allowed(sectors, sectors) == 0);
    CHECK(disk_install_write_allowed(4096, 1) == 0);

    /* Built table: both headers parse, the entries verify, and the names read back. */
    CHECK(gpt_build(sectors, specs, 2, mbr, pri, bak, ents) == 0);
    CHECK(mbr[510] == 0x55 && mbr[511] == 0xAA && mbr[0x1C2] == 0xEE);
    CHECK(gpt_header_parse(pri, &hp) == 0 && hp.my_lba == 1 && hp.alt_lba == sectors - 1);
    CHECK(gpt_header_parse(bak, &hb) == 0 && hb.my_lba == sectors - 1 && hb.alt_lba == 1);
    CHECK(hb.entries_lba == sectors - 33 && hp.entries_lba == 2);
    CHECK(hp.entries_crc == hb.entries_crc);
    CHECK(gpt_entries_verify(&hp, ents, sizeof ents) == 0);
    CHECK(gpt_entry_parse(ents, 128, &part) == 1 && part.first == 2048 && part.last == 4095);
    CHECK(strcmp(part.name, "BRIGHT-ESP") == 0);
    CHECK(gpt_entry_parse(ents + 128, 128, &part) == 1 && part.first == 4096 && part.last == 8158);
    CHECK(strcmp(part.name, "BRIGHT-VOL") == 0);
    CHECK(gpt_entry_parse(ents + 256, 128, &part) == 0);

    /* Invalid plans are refused: overlap, out of range, empty name. */
    specs[1].first = 4000;
    CHECK(gpt_build(sectors, specs, 2, mbr, pri, bak, ents) == -1);
    specs[1].first = 4096;
    specs[1].last = sectors;
    CHECK(gpt_build(sectors, specs, 2, mbr, pri, bak, ents) == -1);
    specs[1].last = 8158;
    specs[1].name = "";
    CHECK(gpt_build(sectors, specs, 2, mbr, pri, bak, ents) == -1);
}

static size_t put_node(uint8_t *p, uint8_t type, uint8_t sub, const uint8_t *body, size_t body_len)
{
    size_t n = 4 + body_len;

    p[0] = type;
    p[1] = sub;
    p[2] = (uint8_t)n;
    p[3] = (uint8_t)(n >> 8);
    memcpy(p + 4, body, body_len);
    return n;
}

static void test_devpath_core(void)
{
    uint8_t path[128];
    size_t len = 0;
    struct bootdev bd;
    static const uint8_t acpi[8] = { 0x41, 0xD0, 0x0A, 0x03, 0, 0, 0, 0 };
    static const uint8_t pci_1f_2[2] = { 0x02, 0x1F };        /* function 2, device 0x1F */
    static const uint8_t pci_4_0[2] = { 0x00, 0x04 };
    static const uint8_t sata_p0[8] = { 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t sata_p3[8] = { 0x03, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t usb[6] = { 0x00, 0x00, 0x05, 0x00, 0x00, 0x00 };
    static const uint8_t end_node[1] = { 0 };

    /* PciRoot / Pci(0x1F,2) / Sata(port 0) / end: the boot disk is SATA port 0 at dev 0x1F fn 2. */
    len = 0;
    len += put_node(path + len, 2, 1, acpi, 8);
    len += put_node(path + len, 1, 1, pci_1f_2, 2);
    len += put_node(path + len, 3, 18, sata_p0 + 0, 6);
    len += put_node(path + len, 0x7F, 0xFF, end_node, 0);
    CHECK(devpath_boot_device(path, len, &bd) == 0);
    CHECK(bd.kind == BRIGHT_BOOTDEV_SATA && bd.pci_dev == 0x1F && bd.pci_fn == 2 && bd.sata_port == 0);

    /* Same controller, port 3. */
    len = 0;
    len += put_node(path + len, 2, 1, acpi, 8);
    len += put_node(path + len, 1, 1, pci_1f_2, 2);
    len += put_node(path + len, 3, 18, sata_p3, 6);
    len += put_node(path + len, 0x7F, 0xFF, end_node, 0);
    CHECK(devpath_boot_device(path, len, &bd) == 0);
    CHECK(bd.kind == BRIGHT_BOOTDEV_SATA && bd.sata_port == 3);

    /* A path through USB is readable and not SATA: nothing SATA can be the boot disk. */
    len = 0;
    len += put_node(path + len, 2, 1, acpi, 8);
    len += put_node(path + len, 1, 1, pci_4_0, 2);
    len += put_node(path + len, 3, 5, usb, 2);
    len += put_node(path + len, 0x7F, 0xFF, end_node, 0);
    CHECK(devpath_boot_device(path, len, &bd) == 0 && bd.kind == BRIGHT_BOOTDEV_OTHER);

    /* SATA with no PCI node before it cannot be placed: unknown. */
    len = 0;
    len += put_node(path + len, 2, 1, acpi, 8);
    len += put_node(path + len, 3, 18, sata_p0, 6);
    len += put_node(path + len, 0x7F, 0xFF, end_node, 0);
    CHECK(devpath_boot_device(path, len, &bd) == -1 && bd.kind == BRIGHT_BOOTDEV_UNKNOWN);

    /* A node that runs past the buffer, or no end node, is malformed. */
    len = 0;
    len += put_node(path + len, 1, 1, pci_1f_2, 2);
    len += put_node(path + len, 3, 18, sata_p0, 6);
    CHECK(devpath_boot_device(path, len, &bd) == -1 && bd.kind == BRIGHT_BOOTDEV_UNKNOWN);
    path[len - 2] = 0x40;
    CHECK(devpath_boot_device(path, len, &bd) == -1);
    CHECK(devpath_boot_device(path, 3, &bd) == -1);
    CHECK(devpath_boot_device(NULL, 0, &bd) == -1 && bd.kind == BRIGHT_BOOTDEV_UNKNOWN);
}

static void test_ps2_and_shell_core(void)
{
    struct ps2_state st;
    char c = 0;
    struct shell_line l;
    int done = 0;

    ps2_state_init(&st);
    /* Letters, digits and symbols, unshifted. */
    CHECK(ps2_translate(&st, 0x1E, &c) == 1 && c == 'a');
    CHECK(ps2_translate(&st, 0x02, &c) == 1 && c == '1');
    CHECK(ps2_translate(&st, 0x39, &c) == 1 && c == ' ');
    CHECK(ps2_translate(&st, 0x1C, &c) == 1 && c == '\n');
    CHECK(ps2_translate(&st, 0x0E, &c) == 1 && c == '\b');
    /* Releases produce nothing. */
    CHECK(ps2_translate(&st, 0x1E | 0x80, &c) == 0);
    /* Shift: held changes the character, released restores it. */
    CHECK(ps2_translate(&st, 0x2A, &c) == 0 && st.shift == 1);
    CHECK(ps2_translate(&st, 0x1E, &c) == 1 && c == 'A');
    CHECK(ps2_translate(&st, 0x02, &c) == 1 && c == '!');
    CHECK(ps2_translate(&st, 0x35, &c) == 1 && c == '?');
    CHECK(ps2_translate(&st, 0x2A | 0x80, &c) == 0 && st.shift == 0);
    CHECK(ps2_translate(&st, 0x36, &c) == 0 && st.shift == 1);
    CHECK(ps2_translate(&st, 0x36 | 0x80, &c) == 0 && st.shift == 0);
    /* Caps lock toggles letters only. */
    CHECK(ps2_translate(&st, 0x3A, &c) == 0 && st.caps == 1);
    CHECK(ps2_translate(&st, 0x10, &c) == 1 && c == 'Q');
    CHECK(ps2_translate(&st, 0x02, &c) == 1 && c == '1');
    CHECK(ps2_translate(&st, 0x2A, &c) == 0);
    CHECK(ps2_translate(&st, 0x10, &c) == 1 && c == 'q');
    CHECK(ps2_translate(&st, 0x2A | 0x80, &c) == 0);
    CHECK(ps2_translate(&st, 0x3A, &c) == 0 && st.caps == 0);
    /* Extended prefix swallows the next byte; unknown codes produce nothing. */
    CHECK(ps2_translate(&st, 0xE0, &c) == 0 && st.prefix == 1);
    CHECK(ps2_translate(&st, 0x48, &c) == 0 && st.prefix == 0);
    CHECK(ps2_translate(&st, 0x7F, &c) == 0);
    CHECK(ps2_translate(&st, 0x01, &c) == 0);

    /* Line editor: append, delete, end, limits, control input. */
    shell_line_init(&l);
    CHECK(shell_line_key(&l, 'h', &done) == 1 && done == 0);
    CHECK(shell_line_key(&l, 'i', &done) == 1);
    CHECK(strcmp(l.buf, "hi") == 0 && l.n == 2);
    CHECK(shell_line_key(&l, '\b', &done) == 1 && strcmp(l.buf, "h") == 0);
    CHECK(shell_line_key(&l, '\b', &done) == 1 && l.n == 0);
    CHECK(shell_line_key(&l, '\b', &done) == 0 && l.n == 0);
    CHECK(shell_line_key(&l, '\t', &done) == 0 && l.n == 0);
    CHECK(shell_line_key(&l, 'x', &done) == 1);
    CHECK(shell_line_key(&l, '\n', &done) == 0 && done == 1);
    CHECK(strcmp(l.buf, "x") == 0);
    shell_line_init(&l);
    {
        size_t k;
        for (k = 0; k < SHELL_LINE_MAX; k++) {
            CHECK(shell_line_key(&l, 'z', &done) == 1);
        }
        CHECK(shell_line_key(&l, 'z', &done) == 0 && l.n == SHELL_LINE_MAX);
    }
}

int main(void)
{
    test_empty_map();
    test_low_memory_reserved();
    test_overlap_most_restrictive_wins();
    test_bad_beats_usable();
    test_unsorted_adjacent_merge();
    test_unaligned_inward();
    test_zero_length_and_tiny();
    test_wrap_is_clamped();
    test_capacity_and_validate();
    test_usable_bytes();
    test_pick_bitmap();
    test_pmm_alloc_all_and_errors();
    test_pmm_init_errors();
    test_paging();
    test_paging_unmap_and_cache_flags();
    test_pmm_contig();
    test_sched_core();
    test_user_range();
    test_paging_user_bit();
    test_ipc_queue();
    test_pci_and_virtio_core();
    test_fs_core();
    test_net_core();
    test_exec_and_listing();
    test_sha256_and_packages();
    test_gfx_core();
    test_apps_core();
    test_ai_core();
    test_security_core();
    test_install_core();
    test_ps2_and_shell_core();
    test_gpt_core();
    test_disk_install_core();
    test_devpath_core();

    printf("unit: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
