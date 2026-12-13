#ifndef BRIGHT_DEVPATH_CORE_H
#define BRIGHT_DEVPATH_CORE_H

/*
 * Pure EFI device path reading (ADR 0022): finds the SATA controller and port a boot device
 * sits on. Shared by the loader and the host unit tests. No UEFI headers.
 */

#include <stddef.h>
#include <stdint.h>

#define BRIGHT_BOOTDEV_UNKNOWN 0u   /* the path could not be read: no disk can be excluded safely */
#define BRIGHT_BOOTDEV_OTHER   1u   /* a readable path that does not go through SATA */
#define BRIGHT_BOOTDEV_SATA    2u   /* a SATA port: pci_dev, pci_fn and sata_port are set */

struct bootdev {
    uint32_t kind;       /* BRIGHT_BOOTDEV_* */
    uint32_t pci_dev;
    uint32_t pci_fn;
    uint32_t sata_port;
};

/*
 * Walks the nodes of an EFI device path of len bytes, which must end with an end-of-path node.
 * A SATA node (type 3, subtype 18) takes the controller from the PCI node just before it.
 * Returns 0 and fills out on a well-formed path; returns -1 and sets kind to UNKNOWN otherwise.
 */
int devpath_boot_device(const uint8_t *path, size_t len, struct bootdev *out);

#endif
