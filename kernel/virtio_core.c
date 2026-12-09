#include "virtio_core.h"

int virtio_vring_layout(uint32_t qsize, struct vring_layout *out)
{
    uint64_t avail_end;

    if (qsize == 0 || qsize > 32768u || (qsize & (qsize - 1)) != 0) {
        return -1;
    }
    out->desc_off = 0;
    out->avail_off = 16ULL * qsize;
    avail_end = out->avail_off + 6 + 2ULL * qsize;     /* flags, idx, ring, used_event */
    out->used_off = (avail_end + VIRTQ_PAGE - 1) & ~(uint64_t)(VIRTQ_PAGE - 1);
    out->total = out->used_off + 6 + 8ULL * qsize;     /* flags, idx, ring of 8-byte elements, avail_event */
    return 0;
}
