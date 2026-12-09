#include "syscall_core.h"

int bright_user_range_ok(uint64_t va, uint64_t len, uint64_t lo, uint64_t hi)
{
    if (len > SYSCALL_WRITE_MAX) return 0;
    if (lo >= hi) return 0;
    if (va < lo || va > hi) return 0;
    if (len > hi - va) return 0;
    return 1;
}
