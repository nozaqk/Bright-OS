#include "sched_core.h"

size_t sched_core_next(struct sched_thread *th, size_t n, size_t current, uint64_t ticks)
{
    size_t i;
    size_t k;

    for (i = 0; i < n; i++) {
        if (th[i].state == SCHED_STATE_SLEEPING && th[i].wake_tick <= ticks) {
            th[i].state = SCHED_STATE_READY;
        }
    }
    for (k = 1; k <= n; k++) {
        size_t j = (current + k) % n;
        if (th[j].state == SCHED_STATE_READY) {
            return j;
        }
    }
    return current;
}
