#ifndef BRIGHT_SCHED_H
#define BRIGHT_SCHED_H

/*
 * Kernel scheduler state and entry points (ADR 0004, ADR 0005). The state lives
 * in one .data object with a non-zero magic, because the kernel must not use .bss.
 */

#include <stddef.h>
#include <stdint.h>

#include "paging.h"
#include "pmm.h"
#include "sched_core.h"

#define SCHED_MAX_THREADS 32
#define SCHED_FRAME_RAX   14       /* saved-frame index of rax (exceptions.S) */
#define SCHED_STACK_FRAMES 4        /* 16 KiB usable kernel stack */
#define SCHED_GUARD_FRAMES 1        /* unmapped page below the stack */
#define KSTATE_MAGIC 0x4B53544154450001ULL

struct kstate {
    uint64_t magic;
    uint64_t ticks;
    uint64_t lapic_base;
    size_t current;
    size_t count;
    struct sched_thread threads[SCHED_MAX_THREADS];
    volatile uint64_t counters[2];
    uint64_t guard_lo;      /* range of the most recent guard page, for the fault handler */
    uint64_t guard_hi;
    BrightPageTables *pt;
    BrightPmm *pmm;
};

extern struct kstate g_kstate;

/* Sets up the scheduler. Thread 0 is the caller (boot context); thread 1 is idle. */
void sched_init(BrightPageTables *pt, BrightPmm *pmm, uint64_t lapic_base);

/* Creates a READY kernel thread that starts at entry(). */
size_t sched_spawn(void (*entry)(void));

/*
 * Creates a READY user thread (ring 3) that starts at rip with rsp as its user
 * stack pointer. rip and rsp must lie in pages the caller has mapped for user use.
 */
size_t sched_spawn_user(uint64_t rip, uint64_t rsp);

/* Blocks the calling thread for `ticks` timer ticks. */
void sched_sleep(uint64_t ticks);

/* Gives up the CPU to the next READY thread. */
void sched_yield(void);

/* Marks the calling kernel thread EXITED and never returns. */
void sched_exit(void);

/*
 * Marks the current thread EXITED and returns the frame of the next thread to run.
 * Used by process exit and by faults in user mode. The current frame is not resumed.
 */
uint64_t *sched_exit_current(uint64_t *frame);

/* Blocks the current thread on IPC; returns the frame of the next thread to run. */
uint64_t *sched_block_current(uint64_t *frame);

/* Makes a blocked thread READY and sets its saved rax (the result of the call it is blocked in). */
void sched_wake_with(size_t idx, uint64_t value);

size_t sched_current(void);
uint32_t sched_thread_state(size_t idx);

/* Timer ticks since boot (1 kHz). */
uint64_t sched_ticks(void);

/* Number of thread slots, and how many are not UNUSED. */
size_t sched_slots(void);

/* Called from irq_dispatch. Each takes the saved frame and returns the frame to resume. */
uint64_t *sched_on_timer(uint64_t *frame);
uint64_t *sched_on_yield(uint64_t *frame);

/* Entry points used by kmain's self-tests. */
void sched_thread_a(void);
void sched_thread_b(void);

/* Writes to thread idx's guard page; the exception handler reports it and halts. */
__attribute__((noreturn)) void sched_fault_guard(size_t idx);

#endif
