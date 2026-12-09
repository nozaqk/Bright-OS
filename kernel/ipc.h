#ifndef BRIGHT_IPC_H
#define BRIGHT_IPC_H

/* Kernel IPC endpoints (ADR 0006). Messages are copied by the kernel. */

#include <stddef.h>
#include <stdint.h>

#define IPC_ENDPOINTS    4
#define IPC_WOULD_BLOCK  (-1000)  /* ipc_try_recv: queue empty, the caller should block */

/* Receives into dst. Returns the length, -EMSGSIZE, or IPC_WOULD_BLOCK. */
int64_t ipc_try_recv(size_t ep, uint8_t *dst, uint32_t maxlen);

/* Registers the calling thread as the endpoint's waiting receiver. Returns 0, or -EBUSY. */
int ipc_wait(size_t ep, size_t thread, uint64_t dst, uint32_t maxlen);

/*
 * Sends a message. Delivers directly to a waiting receiver (waking it with the
 * length as its result) or queues it. Returns the length, -EAGAIN, or -EMSGSIZE.
 */
int64_t ipc_send(size_t ep, const uint8_t *src, uint32_t len);

#endif
