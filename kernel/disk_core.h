#ifndef BRIGHT_DISK_CORE_H
#define BRIGHT_DISK_CORE_H

/*
 * Pure disk-install logic (ADR 0020): the confirmation phrase, the partition plan and the
 * install write gate. No kernel headers; host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

#include "gpt_core.h"

#define DISK_PHRASE_MAX 96
#define DISK_MIN_SECTORS 8192u
#define DISK_ESP_FIRST 2048u
#define DISK_ESP_LAST 4095u
#define DISK_VOL_FIRST 4096u

/*
 * Writes "erase disk N MODEL SECTORS" into out (NUL-terminated), naming the disk number, model
 * and size, so the phrase identifies one disk. Returns the length, or 0 if it does not fit.
 */
size_t disk_install_phrase(unsigned dk, const char *model, uint64_t sectors, char *out, size_t cap);

/*
 * 1 if input equals phrase, ignoring case and leading or trailing spaces; else 0. Inner spacing
 * must match exactly. Confirmation is a typed phrase, never a default.
 */
int disk_confirm_matches(const char *input, const char *phrase);

/*
 * Fills two specs: BRIGHT-ESP (1 MiB at sector 2048) and BRIGHT-VOL (the rest of the usable
 * space from sector 4096). Returns 0, or -1 if the disk is smaller than DISK_MIN_SECTORS.
 */
int disk_plan(uint64_t sectors, struct gpt_spec specs[2]);

/*
 * The install writes only the partition table regions (LBA 0, 1, 2..33 and the last 33 sectors)
 * and the volume marker at DISK_VOL_FIRST. Returns 1 if that sector may be written, else 0.
 */
int disk_install_write_allowed(uint64_t sectors, uint64_t lba);

#endif
