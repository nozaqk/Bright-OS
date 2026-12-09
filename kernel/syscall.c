#include "syscall.h"

#include "../common/serial.h"
#include "kprint.h"
#include "sched.h"
#include "syscall_core.h"
#include "user.h"

/* Saved-frame indices: see exceptions.S (registers pushed in reverse order). */
#define FRAME_RDI 8
#define FRAME_RSI 9
#define FRAME_RAX 14
#define PAGE_BYTES 4096ULL

static uint64_t neg_errno(uint64_t e)
{
    return (uint64_t)(-(int64_t)e);
}

/* Writes a range of the caller's code page to serial. The range is checked first. */
static uint64_t sys_write(uint64_t ptr, uint64_t len)
{
    uint64_t lo;
    uint64_t i;

    if (!user_current_window(&lo)) {
        return neg_errno(SYS_ERR_FAULT);
    }
    if (!bright_user_range_ok(ptr, len, lo, lo + PAGE_BYTES)) {
        return neg_errno(SYS_ERR_FAULT);
    }
    for (i = 0; i < len; i++) {
        char c = (char)*(volatile uint8_t *)(uintptr_t)(ptr + i);
        if (c == '\n') {
            bright_serial_putc('\r'); /* serial output uses CR LF, as the kernel's own lines do */
        }
        bright_serial_putc(c);
    }
    return len;
}

uint64_t *syscall_dispatch(uint64_t *frame)
{
    uint64_t num = frame[FRAME_RAX];
    uint64_t a0 = frame[FRAME_RDI];
    uint64_t a1 = frame[FRAME_RSI];
    uint64_t ret;

    switch (num) {
    case SYS_WRITE:
        ret = sys_write(a0, a1);
        break;
    case SYS_EXIT:
        kputs("process: exit ");
        kput_dec(a0);
        kputs("\n");
        return sched_exit_current(frame);
    default:
        ret = neg_errno(SYS_ERR_NOSYS);
        break;
    }
    frame[FRAME_RAX] = ret;
    return frame;
}
