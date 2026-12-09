#ifndef BRIGHT_IPC_CORE_H
#define BRIGHT_IPC_CORE_H

/* Bounded message queue for IPC endpoints (ADR 0006). Pure; no hardware access. */

#include <stdint.h>

#define IPC_MSG_MAX     64u
#define IPC_QUEUE_DEPTH 4u

struct ipc_queue {
    uint8_t data[IPC_QUEUE_DEPTH][IPC_MSG_MAX];
    uint32_t len[IPC_QUEUE_DEPTH];
    uint32_t head;
    uint32_t count;
};

#define IPC_Q_FULL      (-1)
#define IPC_Q_TOO_BIG   (-2)
#define IPC_Q_EMPTY     (-1)

/* Appends a message. Returns 0, IPC_Q_FULL, or IPC_Q_TOO_BIG. */
int ipc_queue_push(struct ipc_queue *q, const uint8_t *src, uint32_t len);

/*
 * Removes the oldest message into dst. Returns its length, IPC_Q_EMPTY, or
 * IPC_Q_TOO_BIG (the message stays queued if it does not fit in maxlen).
 */
int ipc_queue_pop(struct ipc_queue *q, uint8_t *dst, uint32_t maxlen);

#endif
