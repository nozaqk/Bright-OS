#ifndef BRIGHT_INSTALL_DISK_H
#define BRIGHT_INSTALL_DISK_H

/*
 * Disk installer (ADR 0020): lists the partitions of the bound SATA disk, and erases it and
 * writes a Bright partition layout only after the user types the confirmation phrase.
 */

/* Prints the disk and its partition table. Returns 0, or -1 if there is no disk or no valid table. */
int installdisk_list(void);

/*
 * With no confirmation, prints the phrase to type and writes nothing (returns 1). With a
 * confirmation that does not match, writes nothing (returns 1). With the matching phrase, writes
 * the layout and verifies it by reading it back: returns 0, or -1 on a failed write or check.
 */
int installdisk_run(const char *confirm);

#endif
