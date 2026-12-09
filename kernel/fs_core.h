#ifndef BRIGHT_FS_CORE_H
#define BRIGHT_FS_CORE_H

/* BFS on-disk format and pure logic (ADR 0008). Host-testable: no kernel headers. */

#include <stddef.h>
#include <stdint.h>

#define BFS_SECTOR_SIZE  512u
#define BFS_DATA_START   2u          /* sectors 0 and 1 are the two superblock slots */
#define BFS_MAX_FILES    15u
#define BFS_NAME_FIELD   16u         /* names are NUL-terminated, at most 15 bytes */
#define BFS_VERSION      1u
#define BFS_HEADER_BYTES 40u
#define BFS_ENTRY_BYTES  24u
#define BFS_CRC_OFFSET   508u

#define BFS_OK           0
#define BFS_E_ARG       (-1)
#define BFS_E_MAGIC     (-2)
#define BFS_E_VERSION   (-3)
#define BFS_E_CRC       (-4)
#define BFS_E_FORMAT    (-5)
#define BFS_E_NOSPACE   (-6)
#define BFS_E_FULL      (-7)
#define BFS_E_NOTFOUND  (-8)
#define BFS_E_IO        (-9)

struct bfs_entry {
    char name[BFS_NAME_FIELD];
    uint32_t size;               /* bytes */
    uint32_t start;              /* first sector */
};

struct bfs_super {
    uint64_t generation;
    uint64_t total_sectors;
    uint32_t count;
    struct bfs_entry files[BFS_MAX_FILES];
};

struct bfs_extent {
    uint64_t start;              /* inclusive */
    uint64_t end;                /* exclusive */
};

uint32_t bfs_crc32(const uint8_t *data, size_t len);
uint64_t bfs_sectors_for(uint32_t bytes);
int bfs_name_valid(const char *name);

/* Writes a 512-byte superblock image, with the CRC at offset 508. */
void bfs_super_encode(const struct bfs_super *s, uint8_t out[BFS_SECTOR_SIZE]);

/* Checks magic, version, CRC, device size, names, extents and overlaps. Returns BFS_OK or a BFS_E_* value. */
int bfs_super_decode(const uint8_t in[BFS_SECTOR_SIZE], uint64_t total_sectors, struct bfs_super *s);

/* Index of the named file, or -1. */
int bfs_find(const struct bfs_super *s, const char *name);

/* Fills out with the sector extents in use. Returns how many were written (at most cap). */
size_t bfs_used_extents(const struct bfs_super *s, struct bfs_extent *out, size_t cap);

/* First fit: the lowest start at or after BFS_DATA_START where need sectors are free. */
int bfs_find_run(const struct bfs_extent *used, size_t nused, uint64_t total_sectors,
                 uint64_t need, uint64_t *start);

/* Writes "NAME SIZE\n" into out. Returns the length, or 0 if it does not fit. */
size_t bfs_format_line(const char *name, uint32_t size, char *out, size_t cap);

#endif
