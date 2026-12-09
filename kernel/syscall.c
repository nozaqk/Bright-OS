#include "syscall.h"

#include "../common/serial.h"
#include "ipc.h"
#include "kprint.h"
#include "sched.h"
#include "syscall_core.h"
#include "user.h"

/* Saved-frame indices: see exceptions.S (registers pushed in reverse order). */
#define FRAME_RDI 8
#define FRAME_RSI 9
#define FRAME_RDX 12
#define FRAME_RAX 14

#define ERR_BADF 9

static uint64_t neg_errno(uint64_t e)
{
    return (uint64_t)(-(int64_t)e);
}

/* True if [ptr, ptr+len) lies inside the caller's code and stack pages. */
static int caller_range_ok(uint64_t ptr, uint64_t len)
{
    uint64_t lo;
    uint64_t hi;

    if (!user_current_window(&lo, &hi)) return 0;
    return bright_user_range_ok(ptr, len, lo, hi);
}

static uint64_t sys_write(uint64_t ptr, uint64_t len)
{
    uint64_t i;

    if (!caller_range_ok(ptr, len)) {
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

static uint64_t sys_send(uint64_t handle, uint64_t ptr, uint64_t len)
{
    size_t ep;
    int64_t r;

    if (!user_current_handle(handle, &ep)) return neg_errno(ERR_BADF);
    if (!caller_range_ok(ptr, len)) return neg_errno(SYS_ERR_FAULT);
    r = ipc_send(ep, (const uint8_t *)(uintptr_t)ptr, (uint32_t)len);
    return (uint64_t)r;
}

/* Returns 1 with *ret set when the call completed, or 0 when the caller must block. */
static int sys_recv(uint64_t handle, uint64_t ptr, uint64_t maxlen, uint64_t *ret)
{
    size_t ep;
    int64_t r;

    if (!user_current_handle(handle, &ep)) {
        *ret = neg_errno(ERR_BADF);
        return 1;
    }
    if (!caller_range_ok(ptr, maxlen)) {
        *ret = neg_errno(SYS_ERR_FAULT);
        return 1;
    }
    r = ipc_try_recv(ep, (uint8_t *)(uintptr_t)ptr, (uint32_t)maxlen);
    if (r != IPC_WOULD_BLOCK) {
        *ret = (uint64_t)r;
        return 1;
    }
    if (ipc_wait(ep, sched_current(), ptr, (uint32_t)maxlen) != 0) {
        *ret = neg_errno(16); /* EBUSY: another receiver is already waiting */
        return 1;
    }
    return 0;
}

uint64_t *syscall_dispatch(uint64_t *frame)
{
    uint64_t num = frame[FRAME_RAX];
    uint64_t a0 = frame[FRAME_RDI];
    uint64_t a1 = frame[FRAME_RSI];
    uint64_t a2 = frame[FRAME_RDX];
    uint64_t ret;

    switch (num) {
    case SYS_WRITE:
        ret = sys_write(a0, a1);
        break;
    case SYS_EXIT:
        kputs("process: exit ");
        kput_dec(a0);
        kputs("\n");
        return user_end_current(frame, a0);
    case SYS_SEND:
        ret = sys_send(a0, a1, a2);
        break;
    case SYS_RECV:
        if (!sys_recv(a0, a1, a2, &ret)) {
            /* Blocked: the sender sets this call's result when it delivers. */
            return sched_block_current(frame);
        }
        break;
    default:
        ret = neg_errno(SYS_ERR_NOSYS);
        break;
    }
    frame[FRAME_RAX] = ret;
    return frame;
}
