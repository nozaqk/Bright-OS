#ifndef BRIGHT_AHCI_H
#define BRIGHT_AHCI_H

/*
 * AHCI (SATA) disk driver (ADR 0019). Polled, one disk, 512-byte sectors, DMA through
 * physical frames. Ring 0 only. The caller maps the controller's register block (BAR 5).
 */

#include <stdint.h>

#include "pci.h"

/*
 * Binds the first SATA disk found on the controller's implemented ports. Returns 0 if a disk
 * was identified, else -1. Only one disk is supported in this stage.
 */
int ahci_init(const struct pci_dev *d);

/* Capacity in sectors, or 0 if no disk is bound. */
uint64_t ahci_capacity(void);

/* Model string from IDENTIFY DEVICE (NUL-terminated, trailing spaces removed). */
const char *ahci_model(void);

/* Reads one sector into buf (512 bytes). Returns 0 or -1. */
int ahci_read(uint64_t lba, uint8_t *buf);

/* Writes one sector from buf and flushes the disk's cache. Returns 0 or -1. */
int ahci_write(uint64_t lba, const uint8_t *buf);

#endif
