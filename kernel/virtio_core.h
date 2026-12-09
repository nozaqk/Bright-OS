#ifndef BRIGHT_VIRTIO_CORE_H
#define BRIGHT_VIRTIO_CORE_H

/* Legacy virtqueue layout (ADR 0007). Pure; host-testable. */

#include <stdint.h>

#define VIRTQ_PAGE 4096u

struct vring_layout {
    uint64_t desc_off;   /* descriptor table: 16 bytes per entry */
    uint64_t avail_off;  /* available ring: flags, idx, ring[N] */
    uint64_t used_off;   /* used ring, 4 KiB aligned: flags, idx, ring[N] of {id, len} */
    uint64_t total;      /* bytes to allocate for the whole queue */
};

/* Computes the layout for a queue of qsize entries. qsize must be a power of two, 1..32768. Returns 0 or -1. */
int virtio_vring_layout(uint32_t qsize, struct vring_layout *out);

#endif
