#include "ipc_core.h"

int ipc_queue_push(struct ipc_queue *q, const uint8_t *src, uint32_t len)
{
    uint32_t idx;
    uint32_t i;

    if (len > IPC_MSG_MAX) return IPC_Q_TOO_BIG;
    if (q->count == IPC_QUEUE_DEPTH) return IPC_Q_FULL;

    idx = (q->head + q->count) % IPC_QUEUE_DEPTH;
    for (i = 0; i < len; i++) {
        q->data[idx][i] = src[i];
    }
    q->len[idx] = len;
    q->count++;
    return 0;
}

int ipc_queue_pop(struct ipc_queue *q, uint8_t *dst, uint32_t maxlen)
{
    uint32_t len;
    uint32_t i;

    if (q->count == 0) return IPC_Q_EMPTY;
    len = q->len[q->head];
    if (len > maxlen) return IPC_Q_TOO_BIG;

    for (i = 0; i < len; i++) {
        dst[i] = q->data[q->head][i];
    }
    q->head = (q->head + 1) % IPC_QUEUE_DEPTH;
    q->count--;
    return (int)len;
}
