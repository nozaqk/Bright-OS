#ifndef BRIGHT_AHCI_H
#define BRIGHT_AHCI_H

/*
 * AHCI (SATA) disk driver (ADR 0019, ADR 0021). Polled, 512-byte sectors, DMA through
 * physical frames. Up to AHCI_MAX_DISKS disks across all controllers, numbered in discovery
 * order. Ring 0 only. The caller maps each controller's register block (BAR 5) first.
 */

#include <stdint.h>

#include "pci.h"

#define AHCI_MAX_DISKS 4

/*
 * Binds every SATA disk on the controller's implemented ports that answers IDENTIFY. Returns the
 * number of disks added by this call (0 if none), or -1 on an error.
 */
int ahci_init(const struct pci_dev *d);

/* Number of bound disks. Disk numbers run from 0 to this count minus one. */
int ahci_disk_count(void);

/* Capacity in sectors of disk dk, or 0 if dk is not bound. */
uint64_t ahci_capacity(int dk);

/*
 * Where disk dk is attached: the PCI device and function of its controller, and its SATA port.
 * Returns 0, or -1 if dk is not bound.
 */
int ahci_location(int dk, uint32_t *pci_dev, uint32_t *pci_fn, uint32_t *port);

/* Model string of disk dk from IDENTIFY DEVICE (NUL-terminated, trailing spaces removed). */
const char *ahci_model(int dk);

/* Reads one sector of disk dk into buf (512 bytes). Returns 0 or -1. */
int ahci_read(int dk, uint64_t lba, uint8_t *buf);

/* Writes one sector of disk dk from buf and flushes its cache. Returns 0 or -1. */
int ahci_write(int dk, uint64_t lba, const uint8_t *buf);

#endif
