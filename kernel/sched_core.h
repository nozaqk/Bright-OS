#ifndef BRIGHT_SCHED_CORE_H
#define BRIGHT_SCHED_CORE_H

/*
 * Pure round-robin scheduling decisions (ADR 0004). No hardware access, so the
 * same code runs in the kernel and in host unit tests.
 */

#include <stddef.h>
#include <stdint.h>

#define SCHED_STATE_UNUSED    0u
#define SCHED_STATE_READY     1u
#define SCHED_STATE_SLEEPING  2u
#define SCHED_STATE_EXITED    3u
#define SCHED_STATE_BLOCKED   4u   /* waiting on IPC; only a waker makes it READY */

struct sched_thread {
    uint64_t sp;          /* saved interrupt frame pointer */
    uint64_t wake_tick;   /* valid while SLEEPING */
    uint64_t guard;       /* unmapped guard page address, 0 if none */
    uint64_t kstack_top;  /* kernel stack top, loaded into TSS rsp0 on switch */
    uint32_t state;
    uint32_t reserved;
};

/*
 * Wakes sleepers whose wake_tick has passed, then returns the next READY
 * thread after `current` in round-robin order. `current` itself is returned
 * if it is the only READY thread. Returns `current` if nothing is READY.
 */
size_t sched_core_next(struct sched_thread *th, size_t n, size_t current, uint64_t ticks);

#endif
