#ifndef BRIGHT_HAL_H
#define BRIGHT_HAL_H

/* Hardware abstraction (ADR 0007): driver table, binding, and the DMA allocator. */

#include <stddef.h>
#include <stdint.h>

#include "pci.h"
#include "pmm.h"

struct bright_driver {
    const char *name;
    uint16_t vendor;
    uint16_t device;
    int (*probe)(const struct pci_dev *d);   /* 0 on success (bound), negative if the device is not usable */
};

/* Gives drivers the frame allocator used for DMA memory. Call once, before probing. */
void hal_init(BrightPmm *pmm);
BrightPmm *hal_pmm(void);

/* Calls probe for each matching driver and device. Returns the number of bindings. */
size_t hal_probe_pci(const struct pci_dev *devs, size_t n);

#endif
