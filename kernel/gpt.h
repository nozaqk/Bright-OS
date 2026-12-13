#ifndef BRIGHT_GPT_H
#define BRIGHT_GPT_H

/* Disk layout on the SATA disk: GPT reading, the write gate, and the storage self-test (ADR 0019). */

#include <stddef.h>
#include <stdint.h>

#include "gpt_core.h"

/*
 * Reads the primary GPT from the bound SATA disk and verifies both CRCs and that the backup
 * header is in the last sector. Fills parts with the used entries. Returns 0 or -1.
 */
int gpt_scan(struct gpt_part *parts, size_t cap, size_t *count);

/* Writes one sector only if the write gate allows it (gpt_write_allowed). Returns 0 or -1. */
int gpt_safe_write(const struct gpt_part *parts, size_t n, uint64_t lba, const uint8_t *buf);

/*
 * Storage self-test on the bound disk: finds the BRIGHT-TEST partition, checks its marker,
 * confirms that a write to the partition table is refused, and round-trips a pattern through
 * a sector inside BRIGHT-TEST. Returns 0 on pass, -1 on failure.
 */
int disk_selftest(void);

#endif
