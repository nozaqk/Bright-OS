#ifndef BRIGHT_FS_H
#define BRIGHT_FS_H

/* BFS filesystem: mount, format, copy-on-write commit, read (ADR 0008). */

#include <stddef.h>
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

/* One operation in a transaction: write a file (data, len) or remove a file. Names must be unique in a transaction. */
struct bfs_op {
    const char *name;
    const uint8_t *data;
    uint32_t len;
    int remove;
};

/*
 * Applies all operations under one superblock commit (ADR 0011): either every change
 * is visible after the next mount, or none is. Removals must name existing files.
 * Returns BFS_OK or a BFS_E_* value; on error the volume is unchanged.
 */
int bfs_txn_commit(const struct bfs_op *ops, size_t n);

/* Size in bytes, or BFS_E_NOTFOUND. */
int bfs_file_size(const char *name);

/* Copies up to len bytes starting at offset. Returns the count (0 at end of file), or a negative BFS_E_* value. */
int bfs_read_at(const char *name, uint32_t offset, uint8_t *buf, uint32_t len);

/* Entry index (0-based, in directory order): copies its name (16 bytes) and size. Returns 1, or 0 past the end. */
int bfs_list_entry(uint32_t index, char *name, uint32_t *size);
uint64_t bfs_generation(void);

/* Runs the storage self-test (ADR 0008 validation plan). Returns 0 on pass. Requires a mounted volume. */
int bfs_selftest(void);

#endif
