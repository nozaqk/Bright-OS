#ifndef BRIGHT_GPT_CORE_H
#define BRIGHT_GPT_CORE_H

/*
 * Pure GUID Partition Table logic (ADR 0019): CRC-32, header and entry parsing, and the
 * write gate. No kernel headers; host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

#define GPT_SECTOR      512u
#define GPT_HEADER_MIN  92u
#define GPT_ENTRY_MIN   128u
#define GPT_MAX_ENTRIES 128u
#define GPT_NAME_CHARS  36u   /* UTF-16 units in an entry name, stored here as ASCII */
#define GPT_TEST_NAME   "BRIGHT-TEST"

struct gpt_header {
    uint64_t my_lba;
    uint64_t alt_lba;
    uint64_t first_usable;
    uint64_t last_usable;
    uint64_t entries_lba;
    uint32_t entries_count;
    uint32_t entry_size;
    uint32_t entries_crc;
};

struct gpt_part {
    uint64_t first;
    uint64_t last;      /* inclusive */
    char name[GPT_NAME_CHARS + 1];
};

/* Standard CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320). */
uint32_t gpt_crc32(const uint8_t *data, size_t len);

/*
 * Parses and verifies one 512-byte sector as the primary header (at LBA 1): signature,
 * revision, header size, header CRC, and sane entry geometry. Returns 0 or -1.
 */
int gpt_header_parse(const uint8_t *sector, struct gpt_header *h);

/* Checks that the entry array (count * entry_size bytes) matches the header's CRC. Returns 0 or -1. */
int gpt_entries_verify(const struct gpt_header *h, const uint8_t *entries, size_t len);

/*
 * Reads one entry. Returns 1 if the entry is in use (non-zero type GUID), else 0. The name is
 * the low byte of each UTF-16 unit, up to GPT_NAME_CHARS characters.
 */
int gpt_entry_parse(const uint8_t *entry, uint32_t entry_size, struct gpt_part *p);

/*
 * Write gate: returns 1 only if the sectors [first, first + count) lie entirely inside a
 * partition named GPT_TEST_NAME. Everything else, including the partition table itself,
 * is refused. Returns 0 otherwise.
 */
int gpt_write_allowed(const struct gpt_part *parts, size_t n, uint64_t first, uint64_t count);

/* A partition to create: type GUID, first and last sector (inclusive), ASCII name. */
struct gpt_spec {
    uint8_t type[16];
    uint64_t first;
    uint64_t last;
    const char *name;
};

/*
 * Encodes a protective MBR (512 bytes), the primary header (LBA 1), the backup header (last
 * sector), and the entry array (16384 bytes, written at LBA 2 and LBA sectors-33). Rejects
 * empty or overlapping partitions and any partition outside the usable range. GUIDs are
 * derived from the sector count and the entry index, not random (ADR 0020). Returns 0 or -1.
 */
int gpt_build(uint64_t sectors, const struct gpt_spec *specs, size_t n,
              uint8_t *mbr, uint8_t *pri_hdr, uint8_t *bak_hdr, uint8_t *ents);

#endif
