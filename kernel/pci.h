#ifndef BRIGHT_PCI_H
#define BRIGHT_PCI_H

/* PCI device discovery on bus 0 (ADR 0007). */

#include <stddef.h>
#include <stdint.h>

#define PCI_MAX_DEVICES 16

struct pci_dev {
    uint8_t bus;
    uint8_t dev;
    uint8_t fn;
    uint8_t header_type;
    uint16_t vendor;
    uint16_t device;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t irq_line;
    uint32_t bar[6];
};

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);
void pci_write32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t value);

/* 1 if the function's MSI-X capability exists and is enabled, else 0. */
int pci_msix_enabled(uint8_t bus, uint8_t dev, uint8_t fn);

/* Scans bus 0 and fills out with up to cap functions. Returns the count found. */
size_t pci_scan(struct pci_dev *out, size_t cap);

#endif
