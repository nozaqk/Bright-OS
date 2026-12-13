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

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void wr64(uint8_t *p, uint64_t v)
{
    wr32(p, (uint32_t)v);
    wr32(p + 4, (uint32_t)(v >> 32));
}

static void make_header(uint8_t *h, uint64_t my, uint64_t alt, uint64_t entries_lba,
                        uint64_t sectors, uint32_t ents_crc, const uint8_t *disk_guid)
{
    size_t i;

    for (i = 0; i < GPT_SECTOR; i++) h[i] = 0;
    for (i = 0; i < 8; i++) h[i] = (uint8_t)"EFI PART"[i];
    wr32(h + 8, 0x00010000u);
    wr32(h + 12, GPT_HEADER_MIN);
    wr64(h + 24, my);
    wr64(h + 32, alt);
    wr64(h + 40, 34u);
    wr64(h + 48, sectors - 34u);
    for (i = 0; i < 16; i++) h[56 + i] = disk_guid[i];
    wr64(h + 72, entries_lba);
    wr32(h + 80, GPT_MAX_ENTRIES);
    wr32(h + 84, GPT_ENTRY_MIN);
    wr32(h + 88, ents_crc);
    wr32(h + 16, gpt_crc32(h, GPT_HEADER_MIN));
}

int gpt_build(uint64_t sectors, const struct gpt_spec *specs, size_t n,
              uint8_t *mbr, uint8_t *pri_hdr, uint8_t *bak_hdr, uint8_t *ents)
{
    uint8_t disk_guid[16];
    size_t i;
    size_t j;
    size_t k;
    uint32_t crc;

    if (n == 0 || n > GPT_MAX_ENTRIES || sectors < 128u) return -1;
    for (i = 0; i < n; i++) {
        const char *s = specs[i].name;
        size_t len = 0;

        if (specs[i].first > specs[i].last || specs[i].first < 34u || specs[i].last > sectors - 34u) {
            return -1;
        }
        for (j = 0; s[j] != '\0'; j++) len++;
        if (len == 0 || len > GPT_NAME_CHARS) return -1;
        for (k = 0; k < i; k++) {
            if (specs[i].first <= specs[k].last && specs[k].first <= specs[i].last) return -1;
        }
    }

    for (i = 0; i < (size_t)GPT_MAX_ENTRIES * GPT_ENTRY_MIN; i++) ents[i] = 0;
    for (i = 0; i < n; i++) {
        uint8_t *e = ents + i * GPT_ENTRY_MIN;
        const char *s = specs[i].name;

        for (j = 0; j < 16; j++) e[j] = specs[i].type[j];
        /* Unique GUID: the entry index in the first byte, a fixed pattern elsewhere. */
        for (j = 16; j < 32; j++) e[j] = (uint8_t)(0xB0u + (uint8_t)i + (uint8_t)j);
        wr64(e + 32, specs[i].first);
        wr64(e + 40, specs[i].last);
        for (j = 0; s[j] != '\0'; j++) {
            e[56 + 2 * j] = (uint8_t)s[j];
            e[57 + 2 * j] = 0;
        }
    }
    crc = gpt_crc32(ents, (size_t)GPT_MAX_ENTRIES * GPT_ENTRY_MIN);

    for (i = 0; i < 8; i++) disk_guid[i] = (uint8_t)(sectors >> (8 * i));
    for (i = 0; i < 8; i++) disk_guid[8 + i] = (uint8_t)"BRIGHTGP"[i];

    make_header(pri_hdr, 1, sectors - 1u, 2, sectors, crc, disk_guid);
    make_header(bak_hdr, sectors - 1u, 1, sectors - 33u, sectors, crc, disk_guid);

    for (i = 0; i < GPT_SECTOR; i++) mbr[i] = 0;
    mbr[0x1BE] = 0x00;
    mbr[0x1BF] = 0x00; mbr[0x1C0] = 0x02; mbr[0x1C1] = 0x00;   /* start CHS */
    mbr[0x1C2] = 0xEE;                                          /* protective GPT */
    mbr[0x1C3] = 0xFF; mbr[0x1C4] = 0xFF; mbr[0x1C5] = 0xFF;   /* end CHS */
    wr32(mbr + 0x1C6, 1u);
    wr32(mbr + 0x1CA, sectors - 1u > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)(sectors - 1u));
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    return 0;
}
