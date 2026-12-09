#include <stdint.h>

#include "exceptions.h"
#include "kprint.h"
#include "lapic.h"
#include "sched.h"
#include "syscall.h"

#define VECTOR_INDEX 15 /* frame[15] is the vector (see exceptions.S) */

/* Called from irq_common with the saved frame. Returns the frame to resume. */
uint64_t *irq_dispatch(uint64_t *frame)
{
    uint64_t vector = frame[VECTOR_INDEX];

    if (vector == BRIGHT_TIMER_VECTOR) {
        return sched_on_timer(frame);
    }
    if (vector == BRIGHT_YIELD_VECTOR) {
        return sched_on_yield(frame);
    }
    if (vector == BRIGHT_SYSCALL_VECTOR) {
        return syscall_dispatch(frame);
    }
    if (vector == BRIGHT_SPURIOUS_VECTOR) {
        return frame; /* spurious: no EOI */
    }
    kputs("exception: unexpected interrupt vector ");
    kput_dec(vector);
    kputs("\n");
    kpanic("unexpected external interrupt");
}
