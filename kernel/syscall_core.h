#ifndef BRIGHT_SYSCALL_CORE_H
#define BRIGHT_SYSCALL_CORE_H

/* Pure argument checks for system calls (ADR 0005). No hardware access; host-testable. */

#include <stdint.h>

#define SYSCALL_WRITE_MAX 256u

/*
 * Returns 1 if [va, va+len) lies inside [lo, hi) and len is at most SYSCALL_WRITE_MAX.
 * Overflowing ranges are rejected.
 */
int bright_user_range_ok(uint64_t va, uint64_t len, uint64_t lo, uint64_t hi);

#endif
