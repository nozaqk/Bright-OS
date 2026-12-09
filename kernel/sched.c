#include "sched.h"

#include "arch.h"
#include "gdt.h"
#include "kprint.h"
#include "lapic.h"

/* Non-zero magic keeps this object in .data, which the kernel image maps as RW NX. */
struct kstate g_kstate = { .magic = KSTATE_MAGIC };

#define FRAME_BYTES 4096ULL
#define SAVED_REGS 15
/*
 * Layout of a saved interrupt frame: 15 registers, vector, error, then the CPU's
 * rip, cs, rflags, rsp, ss. In 64-bit mode iretq pops all five CPU words, even on
 * a same-privilege return, so a new thread needs rsp and ss filled in too.
 */
#define FRAME_QUADS (SAVED_REGS + 7)
#define IDX_RIP   (SAVED_REGS + 2)
#define IDX_CS    (SAVED_REGS + 3)
#define IDX_RFLAGS (SAVED_REGS + 4)
#define IDX_RSP   (SAVED_REGS + 5)
#define IDX_SS    (SAVED_REGS + 6)
/* Frame base sits so the frame ends 16 bytes below the stack top; top-8 is the fake return slot. */
#define INITIAL_SP_OFFSET (FRAME_QUADS * 8 + 16)

static void check_magic(void)
{
    if (g_kstate.magic != KSTATE_MAGIC) {
        kpanic("scheduler state corrupted");
    }
}

static void idle_loop(void)
{
    for (;;) {
        __asm__ volatile("sti; hlt");
    }
}

static void counter_a(void)
{
    for (;;) {
        g_kstate.counters[0]++;
    }
}

static void counter_b(void)
{
    for (;;) {
        g_kstate.counters[1]++;
    }
}

static void spawn_index(size_t idx, void (*entry)(void))
{
    uint64_t base;
    uint64_t top;
    uint64_t *f;
    size_t i;

    if (bright_pmm_alloc_contig(g_kstate.pmm, SCHED_GUARD_FRAMES + SCHED_STACK_FRAMES, &base) !=
        BRIGHT_PMM_OK) {
        kpanic("no contiguous frames for thread stack");
    }
    top = base + (SCHED_GUARD_FRAMES + SCHED_STACK_FRAMES) * FRAME_BYTES;

    /* The guard page is the lowest frame of the block. Unmap it so overflow faults. */
    if (bright_paging_unmap(g_kstate.pt, base) != BRIGHT_PAGING_OK) {
        kpanic("could not unmap stack guard page");
    }
    g_kstate.guard_lo = base;
    g_kstate.guard_hi = base + FRAME_BYTES;

    f = (uint64_t *)(uintptr_t)(top - INITIAL_SP_OFFSET);
    for (i = 0; i < FRAME_QUADS; i++) {
        f[i] = 0;
    }
    f[IDX_RIP] = (uint64_t)(uintptr_t)entry;
    f[IDX_CS] = BRIGHT_GDT_CODE64;
    f[IDX_RFLAGS] = 0x202;                 /* IF set, reserved bit 1 */
    f[IDX_RSP] = top - 8;                  /* after iretq: rsp % 16 == 8, as after a call */
    f[IDX_SS] = BRIGHT_GDT_DATA;
    *(uint64_t *)(uintptr_t)(top - 8) = 0; /* fake return address */

    g_kstate.threads[idx].sp = top - INITIAL_SP_OFFSET;
    g_kstate.threads[idx].guard = base;
    g_kstate.threads[idx].wake_tick = 0;
    g_kstate.threads[idx].state = SCHED_STATE_READY;
}

void sched_init(BrightPageTables *pt, BrightPmm *pmm, uint64_t lapic_base)
{
    size_t i;

    g_kstate.pt = pt;
    g_kstate.pmm = pmm;
    g_kstate.lapic_base = lapic_base;
    g_kstate.ticks = 0;
    for (i = 0; i < SCHED_MAX_THREADS; i++) {
        g_kstate.threads[i].state = SCHED_STATE_UNUSED;
        g_kstate.threads[i].sp = 0;
        g_kstate.threads[i].guard = 0;
    }
    g_kstate.threads[0].state = SCHED_STATE_READY;
    g_kstate.current = 0;
    g_kstate.count = 1;
    spawn_index(1, idle_loop);
    g_kstate.count = 2;
}

size_t sched_spawn(void (*entry)(void))
{
    size_t idx;

    check_magic();
    if (g_kstate.count >= SCHED_MAX_THREADS) {
        kpanic("too many threads");
    }
    idx = g_kstate.count++;
    spawn_index(idx, entry);
    return idx;
}

void sched_sleep(uint64_t ticks)
{
    struct sched_thread *t = &g_kstate.threads[g_kstate.current];

    t->wake_tick = g_kstate.ticks + ticks;
    t->state = SCHED_STATE_SLEEPING;
    sched_yield();
}

void sched_yield(void)
{
    __asm__ volatile("int $33" : : : "memory");
}

void sched_exit(void)
{
    g_kstate.threads[g_kstate.current].state = SCHED_STATE_EXITED;
    sched_yield();
    for (;;) {
        __asm__ volatile("hlt");
    }
}

static uint64_t *switch_to_next(uint64_t *frame)
{
    size_t next;

    check_magic();
    g_kstate.threads[g_kstate.current].sp = (uint64_t)(uintptr_t)frame;
    next = sched_core_next(g_kstate.threads, g_kstate.count, g_kstate.current, g_kstate.ticks);
    g_kstate.current = next;
    return (uint64_t *)(uintptr_t)g_kstate.threads[next].sp;
}

uint64_t *sched_on_timer(uint64_t *frame)
{
    check_magic();
    g_kstate.ticks++;
    lapic_eoi(g_kstate.lapic_base);
    return switch_to_next(frame);
}

uint64_t *sched_on_yield(uint64_t *frame)
{
    return switch_to_next(frame);
}

/* Writes to a thread's guard page from the calling context. The store must fault. */
__attribute__((noreturn)) void sched_fault_guard(size_t idx)
{
    uint64_t g = g_kstate.threads[idx].guard;

    if (g == 0) {
        kpanic("sched: thread has no guard page");
    }
    g_kstate.guard_lo = g;
    g_kstate.guard_hi = g + FRAME_BYTES;
    *(volatile uint64_t *)(uintptr_t)g = 0;
    kpanic("sched: write to guard page did not fault");
}

/* Thread entry points used by kmain. */
void sched_thread_a(void)
{
    counter_a();
}

void sched_thread_b(void)
{
    counter_b();
}
