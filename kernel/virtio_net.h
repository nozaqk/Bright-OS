#ifndef BRIGHT_VIRTIO_NET_H
#define BRIGHT_VIRTIO_NET_H

/* virtio network device driver, legacy transport, polling (ADR 0009). */

#include <stddef.h>
#include <stdint.h>

#include "pci.h"

#define VIRTIO_NET_DEVICE_LEGACY 0x1000

/* Probe entry point for hal.c. Returns 0 if the device is bound. */
int virtio_net_probe(const struct pci_dev *d);

/* Copies the device MAC address. Returns 0, or -1 if unbound. */
int virtio_net_mac(uint8_t mac[6]);

/* Transmits one Ethernet frame (at most 1514 bytes) and waits for completion. Returns 0 or -1. */
int virtio_net_send(const uint8_t *frame, size_t len);

/* Receives one frame if available. Returns 1 when a frame was consumed (frame_len 0 if dropped),
 * 0 if none is pending, -1 if unbound. */
int virtio_net_recv(uint8_t *out, size_t cap, size_t *frame_len);

#endif
