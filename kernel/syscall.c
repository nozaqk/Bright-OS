#include "syscall.h"

#include "../common/serial.h"
#include "fs.h"
#include "fs_core.h"
#include "ipc.h"
#include "kprint.h"
#include "sched.h"
#include "syscall_core.h"
#include "user.h"

/* Saved-frame indices: see exceptions.S (registers pushed in reverse order). */
#define FRAME_RDI 8
#define FRAME_RSI 9
#define FRAME_R10 5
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

/* Copies a NUL-terminated file name (at most 15 bytes) from the caller. Returns 0, 1 (fault) or 2 (invalid). */
static int copy_user_name(uint64_t ptr, char name[BFS_NAME_FIELD])
{
    uint64_t lo;
    uint64_t hi;
    uint64_t i;

    if (!user_current_window(&lo, &hi)) return 1;
    for (i = 0; i < BFS_NAME_FIELD; i++) {
        uint8_t c;

        if (!bright_user_range_ok(ptr + i, 1, lo, hi)) return 1;
        c = *(volatile uint8_t *)(uintptr_t)(ptr + i);
        name[i] = (char)c;
        if (c == 0) {
            return bfs_name_valid(name) ? 0 : 2;
        }
    }
    return 2;                          /* no terminator within the field */
}

static uint64_t sys_fs_list(uint64_t index, uint64_t buf, uint64_t cap)
{
    char name[BFS_NAME_FIELD];
    char line[64];
    uint32_t size = 0;
    size_t n;
    uint64_t i;

    if (index > 0xFFFFFFFFu || !bfs_list_entry((uint32_t)index, name, &size)) {
        return 0;                      /* past the last entry */
    }
    n = bfs_format_line(name, size, line, sizeof(line));
    if (n == 0 || n > cap) return neg_errno(SYS_ERR_INVAL);
    if (!caller_range_ok(buf, n)) return neg_errno(SYS_ERR_FAULT);
    for (i = 0; i < n; i++) {
        *(volatile uint8_t *)(uintptr_t)(buf + i) = (uint8_t)line[i];
    }
    return n;
}

static uint64_t sys_fs_read(uint64_t name_ptr, uint64_t offset, uint64_t buf, uint64_t len)
{
    char name[BFS_NAME_FIELD];
    uint8_t chunk[SYSCALL_WRITE_MAX];
    int r;
    uint64_t i;

    if (!caller_range_ok(buf, len)) return neg_errno(SYS_ERR_FAULT);
    r = copy_user_name(name_ptr, name);
    if (r == 1) return neg_errno(SYS_ERR_FAULT);
    if (r == 2) return neg_errno(SYS_ERR_INVAL);
    if (offset > 0xFFFFFFFFu) return 0;

    r = bfs_read_at(name, (uint32_t)offset, chunk, (uint32_t)len);
    if (r == BFS_E_NOTFOUND) return neg_errno(SYS_ERR_NOENT);
    if (r < 0) return neg_errno(SYS_ERR_IO);
    for (i = 0; i < (uint64_t)r; i++) {
        *(volatile uint8_t *)(uintptr_t)(buf + i) = chunk[i];
    }
    return (uint64_t)r;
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
    case SYS_FS_LIST:
        ret = sys_fs_list(a0, a1, a2);
        break;
    case SYS_FS_READ:
        ret = sys_fs_read(a0, a1, a2, frame[FRAME_R10]);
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
