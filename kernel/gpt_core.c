/*
 * Pure GUID Partition Table logic (ADR 0019).
 */

#include "gpt_core.h"

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64(const uint8_t *p)
{
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

uint32_t gpt_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int k;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

int gpt_header_parse(const uint8_t *s, struct gpt_header *h)
{
    static const uint8_t sig[8] = { 'E', 'F', 'I', ' ', 'P', 'A', 'R', 'T' };
    uint32_t hsize;
    uint32_t want_crc;
    uint8_t copy[GPT_SECTOR];
    size_t i;

    for (i = 0; i < 8; i++) {
        if (s[i] != sig[i]) {
            return -1;
        }
    }
    if (rd32(s + 8) != 0x00010000u) {
        return -1;
    }
    hsize = rd32(s + 12);
    if (hsize < GPT_HEADER_MIN || hsize > GPT_SECTOR) {
        return -1;
    }
    /* The header CRC covers hsize bytes with its own CRC field taken as zero. */
    for (i = 0; i < hsize; i++) {
        copy[i] = (i >= 16 && i < 20) ? 0 : s[i];
    }
    want_crc = rd32(s + 16);
    if (gpt_crc32(copy, hsize) != want_crc) {
        return -1;
    }
    if (rd32(s + 20) != 0) {
        return -1;
    }
    h->my_lba = rd64(s + 24);
    h->alt_lba = rd64(s + 32);
    h->first_usable = rd64(s + 40);
    h->last_usable = rd64(s + 48);
    h->entries_lba = rd64(s + 72);
    h->entries_count = rd32(s + 80);
    h->entry_size = rd32(s + 84);
    h->entries_crc = rd32(s + 88);

    if (h->my_lba == 0 || h->alt_lba == 0 || h->entries_lba == 0) {
        return -1;
    }
    if (h->first_usable > h->last_usable) {
        return -1;
    }
    if (h->entries_count == 0 || h->entries_count > GPT_MAX_ENTRIES) {
        return -1;
    }
    if (h->entry_size < GPT_ENTRY_MIN || h->entry_size > GPT_SECTOR || (h->entry_size % 8u) != 0) {
        return -1;
    }
    return 0;
}

int gpt_entries_verify(const struct gpt_header *h, const uint8_t *entries, size_t len)
{
    size_t want = (size_t)h->entries_count * (size_t)h->entry_size;

    if (len != want) {
        return -1;
    }
    return gpt_crc32(entries, len) == h->entries_crc ? 0 : -1;
}

int gpt_entry_parse(const uint8_t *e, uint32_t entry_size, struct gpt_part *p)
{
    size_t i;
    int used = 0;

    if (entry_size < GPT_ENTRY_MIN) {
        return 0;
    }
    for (i = 0; i < 16; i++) {
        if (e[i] != 0) {
            used = 1;
        }
    }
    if (!used) {
        return 0;
    }
    p->first = rd64(e + 32);
    p->last = rd64(e + 40);
    for (i = 0; i < GPT_NAME_CHARS; i++) {
        uint8_t lo = e[56 + 2 * i];
        uint8_t hi = e[57 + 2 * i];

        /* Non-ASCII names are replaced, so a name cannot pass as a different ASCII name. */
        p->name[i] = (hi == 0 && lo >= 0x20 && lo < 0x7F) ? (char)lo : '?';
        if (lo == 0 && hi == 0) {
            break;
        }
    }
    p->name[i] = '\0';
    return 1;
}

static int streq(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

int gpt_write_allowed(const struct gpt_part *parts, size_t n, uint64_t first, uint64_t count)
{
    size_t i;

    if (count == 0 || first + count < first) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!streq(parts[i].name, GPT_TEST_NAME)) {
            continue;
        }
        if (parts[i].first <= first && first + count - 1 <= parts[i].last) {
            return 1;
        }
    }
    return 0;
}
