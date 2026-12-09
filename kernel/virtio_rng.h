#ifndef BRIGHT_VIRTIO_RNG_H
#define BRIGHT_VIRTIO_RNG_H

/* virtio entropy device driver, legacy transport, polling (ADR 0007). */

#include <stdint.h>

#include "pci.h"

#define VIRTIO_VENDOR_ID         0x1AF4
#define VIRTIO_RNG_DEVICE_LEGACY 0x1005

/* Probe entry point for hal.c. Returns 0 if the device is bound. */
int virtio_rng_probe(const struct pci_dev *d);

/* Reads up to 256 bytes of entropy into buf. Returns the count, or -1 on timeout or if unbound. */
int virtio_rng_read(uint8_t *buf, uint32_t len);

/* Reads 32 bytes twice from the device; passes if neither is all zero and they differ. */
int virtio_rng_selftest(void);

#endif
