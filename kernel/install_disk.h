#ifndef BRIGHT_INSTALL_DISK_H
#define BRIGHT_INSTALL_DISK_H

#include <stdint.h>

/*
 * Disk installer (ADR 0020, ADR 0021): lists the SATA disks and their partitions, and erases a
 * chosen disk and writes a Bright partition layout only after the user types that disk's phrase.
 */

/*
 * Records the boot device from the loader's boot information (layout 4). kind is one of
 * BRIGHT_BOOTDEV_* (common/devpath_core.h). Call once, before the shell runs.
 */
void installdisk_set_boot(uint32_t kind, uint32_t pci_dev, uint32_t pci_fn, uint32_t port);

/* Prints every SATA disk and its partition table. Returns 0, or -1 if there is no disk. */
int installdisk_list(void);

/*
 * arg empty: prints how to choose a disk, writes nothing (returns 1).
 * arg a disk number: prints the disk, the partitions it would lose, and its phrase (returns 1).
 * arg the phrase of a disk, typed exactly: erases that disk and writes the layout; returns 0 on
 * success or -1 if a write or the read-back check failed.
 * Any other arg: prints that nothing was written (returns 1).
 */
int installdisk_run(const char *arg);

#endif
