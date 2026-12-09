#include "fs_core.h"

static const uint8_t BFS_MAGIC[8] = { 'B', 'R', 'I', 'G', 'H', 'T', 'F', 'S' };

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void put_le64(uint8_t *p, uint64_t v)
{
    put_le32(p, (uint32_t)(v & 0xFFFFFFFFu));
    put_le32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get_le64(const uint8_t *p)
{
    return (uint64_t)get_le32(p) | ((uint64_t)get_le32(p + 4) << 32);
}

uint32_t bfs_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    unsigned k;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (k = 0; k < 8; k++) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

uint64_t bfs_sectors_for(uint32_t bytes)
{
    return ((uint64_t)bytes + BFS_SECTOR_SIZE - 1) / BFS_SECTOR_SIZE;
}

int bfs_name_valid(const char *name)
{
    size_t i;

    if (name == NULL) return 0;
    for (i = 0; i < BFS_NAME_FIELD; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == 0) return i > 0;
        if (c < 0x21 || c > 0x7E) return 0;
    }
    return 0;                    /* no terminator within the field */
}

/* Compares a stored 16-byte name with a NUL-terminated name. Stops at the terminator. */
static int name_equal(const char stored[BFS_NAME_FIELD], const char *name)
{
    size_t i;

    for (i = 0; i < BFS_NAME_FIELD; i++) {
        if (stored[i] != name[i]) return 0;
        if (name[i] == 0) return 1;
    }
    return 1;
}

static int stored_equal(const char a[BFS_NAME_FIELD], const char b[BFS_NAME_FIELD])
{
    size_t i;

    for (i = 0; i < BFS_NAME_FIELD; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

void bfs_super_encode(const struct bfs_super *s, uint8_t out[BFS_SECTOR_SIZE])
{
    size_t i;
    size_t k;

    for (i = 0; i < BFS_SECTOR_SIZE; i++) {
        out[i] = 0;
    }
    for (k = 0; k < 8; k++) {
        out[k] = BFS_MAGIC[k];
    }
    put_le32(out + 8, BFS_VERSION);
    put_le64(out + 16, s->generation);
    put_le64(out + 24, s->total_sectors);
    put_le32(out + 32, s->count);
    for (i = 0; i < s->count && i < BFS_MAX_FILES; i++) {
        uint8_t *e = out + BFS_HEADER_BYTES + i * BFS_ENTRY_BYTES;
        for (k = 0; k < BFS_NAME_FIELD; k++) {
            e[k] = (uint8_t)s->files[i].name[k];
        }
        put_le32(e + 16, s->files[i].size);
        put_le32(e + 20, s->files[i].start);
    }
    put_le32(out + BFS_CRC_OFFSET, bfs_crc32(out, BFS_CRC_OFFSET));
}

int bfs_super_decode(const uint8_t in[BFS_SECTOR_SIZE], uint64_t total_sectors, struct bfs_super *s)
{
    struct bfs_super t;
    size_t i;
    size_t j;
    size_t k;
    uint32_t count;

    for (k = 0; k < 8; k++) {
        if (in[k] != BFS_MAGIC[k]) return BFS_E_MAGIC;
    }
    if (get_le32(in + 8) != BFS_VERSION) return BFS_E_VERSION;
    if (get_le32(in + BFS_CRC_OFFSET) != bfs_crc32(in, BFS_CRC_OFFSET)) return BFS_E_CRC;

    t.generation = get_le64(in + 16);
    t.total_sectors = get_le64(in + 24);
    count = get_le32(in + 32);
    if (t.generation == 0) return BFS_E_FORMAT;
    if (total_sectors < BFS_DATA_START || t.total_sectors != total_sectors) return BFS_E_FORMAT;
    if (count > BFS_MAX_FILES) return BFS_E_FORMAT;
    t.count = count;

    for (i = 0; i < count; i++) {
        const uint8_t *e = in + BFS_HEADER_BYTES + i * BFS_ENTRY_BYTES;
        uint64_t sectors;

        for (k = 0; k < BFS_NAME_FIELD; k++) {
            t.files[i].name[k] = (char)e[k];
        }
        if (!bfs_name_valid(t.files[i].name)) return BFS_E_FORMAT;
        for (j = 0; j < i; j++) {
            if (stored_equal(t.files[i].name, t.files[j].name)) return BFS_E_FORMAT;
        }

        t.files[i].size = get_le32(e + 16);
        t.files[i].start = get_le32(e + 20);
        sectors = bfs_sectors_for(t.files[i].size);
        if (t.files[i].start < BFS_DATA_START) return BFS_E_FORMAT;
        if (t.files[i].start > total_sectors || sectors > total_sectors - t.files[i].start) {
            return BFS_E_FORMAT;
        }
        for (j = 0; j < i && sectors > 0; j++) {
            uint64_t sj = bfs_sectors_for(t.files[j].size);
            uint64_t a = t.files[i].start;
            uint64_t b = t.files[j].start;
            if (sj > 0 && a < b + sj && b < a + sectors) return BFS_E_FORMAT;
        }
    }

    *s = t;
    return BFS_OK;
}

int bfs_find(const struct bfs_super *s, const char *name)
{
    uint32_t i;

    if (name == NULL) return -1;
    for (i = 0; i < s->count; i++) {
        if (name_equal(s->files[i].name, name)) return (int)i;
    }
    return -1;
}

size_t bfs_used_extents(const struct bfs_super *s, struct bfs_extent *out, size_t cap)
{
    size_t n = 0;
    uint32_t i;

    for (i = 0; i < s->count; i++) {
        uint64_t sectors = bfs_sectors_for(s->files[i].size);
        if (sectors == 0) continue;
        if (n < cap) {
            out[n].start = s->files[i].start;
            out[n].end = (uint64_t)s->files[i].start + sectors;
        }
        n++;
    }
    return n < cap ? n : cap;
}

int bfs_find_run(const struct bfs_extent *used, size_t nused, uint64_t total_sectors,
                 uint64_t need, uint64_t *start)
{
    uint64_t s = BFS_DATA_START;
    size_t i;
    int moved;

    if (need == 0 || start == NULL) return BFS_E_ARG;
    for (;;) {
        if (s > total_sectors || need > total_sectors - s) return BFS_E_NOSPACE;
        moved = 0;
        for (i = 0; i < nused; i++) {
            if (s < used[i].end && used[i].start < s + need) {
                s = used[i].end;         /* skip past the conflicting extent; s strictly increases */
                moved = 1;
                break;
            }
        }
        if (!moved) {
            *start = s;
            return BFS_OK;
        }
    }
}

size_t bfs_format_line(const char *name, uint32_t size, char *out, size_t cap)
{
    char digits[10];
    size_t nd = 0;
    size_t n = 0;
    size_t i;

    if (name == NULL || out == NULL) return 0;
    do {
        digits[nd++] = (char)('0' + size % 10);
        size /= 10;
    } while (size != 0 && nd < sizeof(digits));

    for (i = 0; i < BFS_NAME_FIELD && name[i] != 0; i++) {
        n++;
    }
    if (n == 0 || n + 1 + nd + 1 > cap) return 0;

    for (i = 0; i < n; i++) {
        out[i] = name[i];
    }
    out[n] = ' ';
    n++;
    while (nd > 0) {
        out[n++] = digits[--nd];
    }
    out[n++] = '\n';
    return n;
}
