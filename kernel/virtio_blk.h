#ifndef BRIGHT_VIRTIO_BLK_H
#define BRIGHT_VIRTIO_BLK_H

/* virtio block device driver, legacy transport, polling (ADR 0008). */

#include <stdint.h>

#include "pci.h"

#define VIRTIO_BLK_DEVICE_LEGACY 0x1001

/* Probe entry point for hal.c. Returns 0 if the device is bound. */
int virtio_blk_probe(const struct pci_dev *d);

/* Capacity in 512-byte sectors, or 0 if no device is bound. */
uint64_t virtio_blk_capacity(void);

/* Transfers one sector. buf must hold 512 bytes. Returns 0 on success. Callers validate the sector (block.c). */
int virtio_blk_read(uint64_t sector, uint8_t *buf);
int virtio_blk_write(uint64_t sector, const uint8_t *buf);

#endif
