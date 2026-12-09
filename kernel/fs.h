#ifndef BRIGHT_FS_H
#define BRIGHT_FS_H

/* BFS filesystem: mount, format, copy-on-write commit, read (ADR 0008). */

#include <stdint.h>

/* Formats an empty volume (generation 1) if no valid superblock exists. Returns 0 or -1. */
int bfs_format(void);

/* Picks the valid superblock with the highest generation. Returns 0, or -1 if neither slot is valid. */
int bfs_mount(void);

/* Writes data to free sectors, then commits a new superblock. Replaces an existing name. Returns BFS_OK or BFS_E_*. */
int bfs_write_file(const char *name, const uint8_t *data, uint32_t len);

/* Writes data to free sectors without committing. Not visible after a remount. */
int bfs_write_uncommitted(const char *name, const uint8_t *data, uint32_t len);

/* Returns the file size, or a negative BFS_E_* value. cap must be at least the file size. */
int bfs_read_file(const char *name, uint8_t *buf, uint32_t cap);

int bfs_exists(const char *name);
uint64_t bfs_generation(void);

/* Runs the storage self-test (ADR 0008 validation plan). Returns 0 on pass. Requires a mounted volume. */
int bfs_selftest(void);

#endif
