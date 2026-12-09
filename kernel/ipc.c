#include "ipc.h"

#include "ipc_core.h"
#include "kprint.h"
#include "sched.h"

#define IPC_MAGIC 0x4950430000000001ULL  /* non-zero: keeps this object in .data */
#define ERR_AGAIN   11
#define ERR_MSGSIZE 90

struct endpoint {
    struct ipc_queue q;
    int waiting;
    size_t thread;
    uint64_t dst;
    uint32_t maxlen;
};

struct ipc_state {
    uint64_t magic;
    struct endpoint ep[IPC_ENDPOINTS];
};

static struct ipc_state g_ipc = { .magic = IPC_MAGIC };

static struct endpoint *endpoint_at(size_t ep)
{
    if (ep >= IPC_ENDPOINTS || g_ipc.magic != IPC_MAGIC) {
        kpanic("ipc: bad endpoint");
    }
    return &g_ipc.ep[ep];
}

int64_t ipc_try_recv(size_t ep, uint8_t *dst, uint32_t maxlen)
{
    int r = ipc_queue_pop(&endpoint_at(ep)->q, dst, maxlen);

    if (r >= 0) return r;
    if (r == IPC_Q_TOO_BIG) return -ERR_MSGSIZE;
    return IPC_WOULD_BLOCK;
}

int ipc_wait(size_t ep, size_t thread, uint64_t dst, uint32_t maxlen)
{
    struct endpoint *e = endpoint_at(ep);

    if (e->waiting) return -16; /* EBUSY */
    e->waiting = 1;
    e->thread = thread;
    e->dst = dst;
    e->maxlen = maxlen;
    return 0;
}

int64_t ipc_send(size_t ep, const uint8_t *src, uint32_t len)
{
    struct endpoint *e = endpoint_at(ep);
    int r;

    if (len > IPC_MSG_MAX) return -ERR_MSGSIZE;

    if (e->waiting) {
        uint8_t *dst = (uint8_t *)(uintptr_t)e->dst;
        uint32_t i;

        if (len > e->maxlen) return -ERR_MSGSIZE; /* the waiter stays, the message is not taken */
        for (i = 0; i < len; i++) {
            dst[i] = src[i];
        }
        e->waiting = 0;
        sched_wake_with(e->thread, len);
        return len;
    }

    r = ipc_queue_push(&e->q, src, len);
    if (r == 0) return len;
    if (r == IPC_Q_TOO_BIG) return -ERR_MSGSIZE;
    return -ERR_AGAIN;
}
