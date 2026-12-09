#ifndef BRIGHT_VIRTIO_H
#define BRIGHT_VIRTIO_H

/* Shared legacy virtio-pci transport (ADR 0007, ADR 0008, ADR 0009). Polling only. */

#include <stdint.h>

#include "pci.h"
#include "virtio_core.h"

/* Legacy register block, offsets from the I/O BAR. */
#define VIRTIO_REG_DEVICE_FEATURES 0x00
#define VIRTIO_REG_GUEST_FEATURES  0x04
#define VIRTIO_REG_QUEUE_PFN       0x08
#define VIRTIO_REG_QUEUE_SIZE      0x0C
#define VIRTIO_REG_QUEUE_SELECT    0x0E
#define VIRTIO_REG_QUEUE_NOTIFY    0x10
#define VIRTIO_REG_STATUS          0x12
#define VIRTIO_REG_CONFIG          0x14   /* device config; 0x18 when MSI-X is enabled */

#define VIRTIO_STATUS_ACKNOWLEDGE  0x01
#define VIRTIO_STATUS_DRIVER       0x02
#define VIRTIO_STATUS_DRIVER_OK    0x04
#define VIRTIO_STATUS_FAILED       0x80

#define VIRTQ_DESC_F_NEXT          0x0001
#define VIRTQ_DESC_F_WRITE         0x0002

struct vring_desc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} __attribute__((packed));

_Static_assert(sizeof(struct vring_desc) == 16, "virtq descriptor is 16 bytes");

struct virtq {
    uint16_t io;
    uint16_t index;
    uint32_t size;
    struct vring_layout layout;
    uint64_t pa;
    uint16_t avail_idx;
    uint16_t last_used;
};

/* Enables I/O decoding and bus mastering for the device. Returns its I/O base, or 0 if BAR 0 is not I/O. */
uint16_t virtio_pci_enable(const struct pci_dev *d);

/* Reset, acknowledge, claim, accept no optional features. */
void virtio_device_begin(uint16_t io);

/* As above, but requires every feature bit in `wanted`. Returns 0, or -1 if the device lacks one. */
int virtio_device_begin_features(uint16_t io, uint32_t wanted);

void virtio_device_ready(uint16_t io);
void virtio_device_fail(uint16_t io);

/* Sets up queue `index`: allocates and zeroes its memory, and tells the device where it is. */
int virtio_queue_setup(struct virtq *q, uint16_t io, uint16_t index);

volatile struct vring_desc *virtq_desc(const struct virtq *q, uint32_t i);

/* Publishes descriptor chain `head` in the available ring without notifying the device. */
void virtio_queue_push(struct virtq *q, uint16_t head);

/* Notifies the device that the available ring has new entries. */
void virtio_queue_kick(struct virtq *q);

/* Publishes `head` and notifies the device. */
void virtio_queue_submit(struct virtq *q, uint16_t head);

/* Takes one completed element from the used ring without blocking. Returns 1 with its id and length, or 0 if none. */
int virtio_queue_poll(struct virtq *q, uint32_t *id, uint32_t *len);

/* Polls the used ring until an element completes. Returns 0 and its length, or -1 on timeout. */
int virtio_queue_wait(struct virtq *q, uint32_t *len);

/* Allocates `bytes` of zeroed, physically contiguous DMA memory. Returns 0 or -1. */
int virtio_dma_alloc(uint64_t bytes, uint64_t *pa);

/* Reads a 32-bit device configuration field. */
uint32_t virtio_config_read32(uint16_t io, uint16_t cfg_off, uint32_t field_off);

/* Configuration offset for a device: 0x18 if its MSI-X capability is enabled, else 0x14. */
uint16_t virtio_config_offset(const struct pci_dev *d);

#endif
