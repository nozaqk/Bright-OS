#ifndef BRIGHT_BPK_CORE_H
#define BRIGHT_BPK_CORE_H

/*
 * Packages, catalogue and registry (ADR 0011). Pure; host-testable.
 *
 * Package file (BPK1): an 80-byte header, then the payload.
 *   0..3    magic "BPK1"
 *   4..7    format version, little-endian u32, 1
 *   8..23   package name, NUL-padded
 *   24..39  package version, NUL-padded
 *   40..43  file count, little-endian u32, 1..8
 *   44..47  payload length, little-endian u32
 *   48..79  SHA-256 of the payload
 * Payload: per file, a 16-byte NUL-padded name, a little-endian u32 size, then the data.
 *
 * Catalogue (text): one line per package, "NAME VERSION SHA256HEX SIZE\n", where the
 * digest and size cover the whole package file.
 *
 * Registry (text): one line per installed file, "PACKAGE VERSION FILE\n".
 */

#include <stddef.h>
#include <stdint.h>

#define BPK_HEADER_BYTES   80u
#define BPK_ENTRY_BYTES    20u
#define BPK_MAX_FILES      8u
#define BPK_MAX_PAYLOAD    12288u
#define BPK_MAX_FILE_BYTES (BPK_HEADER_BYTES + BPK_MAX_PAYLOAD)
#define BPK_NAME_FIELD    16u

#define BPK_OK          0
#define BPK_E_FORMAT   (-1)
#define BPK_E_DIGEST   (-2)

struct bpk_file {
    char name[BPK_NAME_FIELD];
    const uint8_t *data;
    uint32_t size;
};

struct bpk_pkg {
    char name[BPK_NAME_FIELD];
    char version[BPK_NAME_FIELD];
    uint32_t count;
    struct bpk_file files[BPK_MAX_FILES];
};

struct bpk_catalog_entry {
    char name[BPK_NAME_FIELD];
    char version[BPK_NAME_FIELD];
    uint8_t digest[32];
    uint32_t size;
};

/* A name is 1 to 15 printable ASCII characters (no spaces), NUL-terminated within 16 bytes. */
int bpk_name_ok(const char *s);

/* Writes "NAME.bpk" into out (16 bytes). Returns 0, or -1 if the result would not fit. */
int bpk_package_file(const char *name, char out[BPK_NAME_FIELD]);

/* Parses and verifies a package. Returns BPK_OK (out's file data points into file), BPK_E_FORMAT or BPK_E_DIGEST. */
int bpk_parse(const uint8_t *file, size_t len, struct bpk_pkg *out);

/* Writes a package file. Returns its length, or 0 if the inputs are unusable or cap is small. */
size_t bpk_build(uint8_t *out, size_t cap, const char *name, const char *version,
                 const struct bpk_file *files, uint32_t count);

/* Finds a package in catalogue text. Returns 0 and fills out, or -1 if absent or malformed. */
int bpk_catalog_find(const char *text, size_t len, const char *name, struct bpk_catalog_entry *out);

/* Writes one catalogue line. Returns its length, or 0 if it does not fit. */
size_t bpk_catalog_line(const char *name, const char *version, const uint8_t digest[32],
                        uint32_t size, char *out, size_t cap);

/* Iterates registry text. Returns 1 with the fields, 0 at end, -1 if malformed. *pos starts at 0. */
int bpk_registry_next(const char *text, size_t len, size_t *pos,
                      char pkg[BPK_NAME_FIELD], char ver[BPK_NAME_FIELD], char file[BPK_NAME_FIELD]);

/* Writes one registry line. Returns its length, or 0 if it does not fit. */
size_t bpk_registry_line(const char *pkg, const char *ver, const char *file, char *out, size_t cap);

#endif
