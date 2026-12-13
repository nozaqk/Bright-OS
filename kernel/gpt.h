#ifndef BRIGHT_GPT_H
#define BRIGHT_GPT_H

/* Disk layout on a SATA disk: GPT reading, the write gate, and the disk self-test (ADR 0019, ADR 0021). */

#include <stddef.h>
#include <stdint.h>

#include "gpt_core.h"

/*
 * Reads the primary GPT of disk dk and verifies both CRCs and that the backup header is in the
 * last sector. Fills parts with the used entries. Returns 0 or -1.
 */
int gpt_scan(int dk, struct gpt_part *parts, size_t cap, size_t *count);

/* Writes one sector of disk dk only if the write gate allows it (gpt_write_allowed). Returns 0 or -1. */
int gpt_safe_write(int dk, const struct gpt_part *parts, size_t n, uint64_t lba, const uint8_t *buf);

/*
 * Storage self-test on disk dk, if it has a BRIGHT-TEST partition: checks the marker, confirms
 * that a write to the partition table is refused, and round-trips a pattern inside BRIGHT-TEST.
 * Returns 0 on pass, 1 if the disk has no test partition (skipped), -1 on failure.
 */
int disk_selftest(int dk);

#endif
