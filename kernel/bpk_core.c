#include "bpk_core.h"

#include "sha256.h"

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_name(uint8_t *dst, const char *name)
{
    size_t i;

    for (i = 0; i < BPK_NAME_FIELD; i++) {
        dst[i] = (i < BPK_NAME_FIELD && name[i] != 0) ? (uint8_t)name[i] : 0;
        if (name[i] == 0) {
            for (; i < BPK_NAME_FIELD; i++) dst[i] = 0;
            break;
        }
    }
}

static int fields_equal(const char *a, const char *b)
{
    size_t i;

    for (i = 0; i < BPK_NAME_FIELD; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

int bpk_name_ok(const char *s)
{
    size_t i;

    if (s == NULL) return 0;
    for (i = 0; i < BPK_NAME_FIELD; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0) return i > 0;
        if (c < 0x21 || c > 0x7E) return 0;
    }
    return 0;
}

int bpk_package_file(const char *name, char out[BPK_NAME_FIELD])
{
    static const char ext[] = ".bpk";
    size_t n = 0;
    size_t i;

    if (!bpk_name_ok(name)) return -1;
    while (name[n] != 0) n++;
    if (n + sizeof(ext) - 1 >= BPK_NAME_FIELD) return -1;
    for (i = 0; i < n; i++) out[i] = name[i];
    for (i = 0; i < sizeof(ext) - 1; i++) out[n + i] = ext[i];
    out[n + sizeof(ext) - 1] = 0;
    return 0;
}

int bpk_parse(const uint8_t *file, size_t len, struct bpk_pkg *out)
{
    uint8_t digest[32];
    uint32_t count;
    uint32_t payload_len;
    const uint8_t *payload;
    size_t off = 0;
    uint32_t i;
    uint32_t k;

    if (file == NULL || out == NULL || len < BPK_HEADER_BYTES) return BPK_E_FORMAT;
    if (file[0] != 'B' || file[1] != 'P' || file[2] != 'K' || file[3] != '1') return BPK_E_FORMAT;
    if (get_le32(file + 4) != 1u) return BPK_E_FORMAT;

    for (i = 0; i < BPK_NAME_FIELD; i++) {
        out->name[i] = (char)file[8 + i];
        out->version[i] = (char)file[24 + i];
    }
    if (!bpk_name_ok(out->name) || !bpk_name_ok(out->version)) return BPK_E_FORMAT;

    count = get_le32(file + 40);
    payload_len = get_le32(file + 44);
    if (count == 0 || count > BPK_MAX_FILES) return BPK_E_FORMAT;
    if (payload_len > BPK_MAX_PAYLOAD) return BPK_E_FORMAT;
    if (len != (size_t)BPK_HEADER_BYTES + payload_len) return BPK_E_FORMAT;

    payload = file + BPK_HEADER_BYTES;
    sha256(payload, payload_len, digest);
    for (k = 0; k < 32; k++) {
        if (digest[k] != file[48 + k]) return BPK_E_DIGEST;
    }

    for (i = 0; i < count; i++) {
        struct bpk_file *f = &out->files[i];
        uint32_t size;
        uint32_t j;

        if (payload_len - off < BPK_ENTRY_BYTES) return BPK_E_FORMAT;
        for (k = 0; k < BPK_NAME_FIELD; k++) {
            f->name[k] = (char)payload[off + k];
        }
        if (!bpk_name_ok(f->name)) return BPK_E_FORMAT;
        for (j = 0; j < i; j++) {
            if (fields_equal(out->files[j].name, f->name)) return BPK_E_FORMAT;
        }
        size = get_le32(payload + off + BPK_NAME_FIELD);
        off += BPK_ENTRY_BYTES;
        if (size > payload_len - off) return BPK_E_FORMAT;
        f->size = size;
        f->data = payload + off;
        off += size;
    }
    if (off != payload_len) return BPK_E_FORMAT;

    out->count = count;
    return BPK_OK;
}

size_t bpk_build(uint8_t *out, size_t cap, const char *name, const char *version,
                 const struct bpk_file *files, uint32_t count)
{
    size_t off = BPK_HEADER_BYTES;
    uint32_t i;
    uint32_t k;

    if (out == NULL || name == NULL || version == NULL || files == NULL) return 0;
    if (count == 0 || count > BPK_MAX_FILES) return 0;
    if (!bpk_name_ok(name) || !bpk_name_ok(version)) return 0;

    for (i = 0; i < count; i++) {
        const struct bpk_file *f = &files[i];

        if (!bpk_name_ok(f->name) || f->data == NULL || f->size > BPK_MAX_PAYLOAD) return 0;
        if (off + BPK_ENTRY_BYTES + f->size > cap) return 0;
        if (off + BPK_ENTRY_BYTES + f->size - BPK_HEADER_BYTES > BPK_MAX_PAYLOAD) return 0;
        put_name(out + off, f->name);
        put_le32(out + off + BPK_NAME_FIELD, f->size);
        off += BPK_ENTRY_BYTES;
        for (k = 0; k < f->size; k++) {
            out[off + k] = f->data[k];
        }
        off += f->size;
    }

    out[0] = 'B'; out[1] = 'P'; out[2] = 'K'; out[3] = '1';
    put_le32(out + 4, 1u);
    put_name(out + 8, name);
    put_name(out + 24, version);
    put_le32(out + 40, count);
    put_le32(out + 44, (uint32_t)(off - BPK_HEADER_BYTES));
    sha256(out + BPK_HEADER_BYTES, off - BPK_HEADER_BYTES, out + 48);
    return off;
}

/* Splits [from, to) into single-space separated tokens. Returns the count, or -1 if malformed. */
static int split_line(const char *t, size_t from, size_t to, size_t *ts, size_t *te, int max)
{
    size_t i = from;
    int n = 0;

    if (from >= to) return -1;
    while (i < to) {
        size_t s = i;

        while (i < to && t[i] != ' ') i++;
        if (i == s || n >= max) return -1;
        ts[n] = s;
        te[n] = i;
        n++;
        if (i < to) {
            i++;
            if (i == to) return -1;      /* trailing space */
        }
    }
    return n;
}

/* Finds the next line. Returns 1 with [start, end) and *pos advanced past the newline, 0 at end, -1 if unterminated. */
static int next_line(const char *t, size_t len, size_t *pos, size_t *start, size_t *end)
{
    size_t i = *pos;

    if (i >= len) return 0;
    *start = i;
    while (i < len && t[i] != '\n') i++;
    if (i >= len) return -1;
    *end = i;
    *pos = i + 1;
    return 1;
}

/* Copies a token into a NUL-padded field. Returns -1 if it is empty or longer than 15 bytes. */
static int token_to_field(const char *t, size_t s, size_t e, char field[BPK_NAME_FIELD])
{
    size_t i;

    if (e <= s || e - s > BPK_NAME_FIELD - 1) return -1;
    for (i = 0; i < BPK_NAME_FIELD; i++) field[i] = 0;
    for (i = s; i < e; i++) field[i - s] = t[i];
    return 0;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int bpk_catalog_find(const char *text, size_t len, const char *name, struct bpk_catalog_entry *out)
{
    size_t pos = 0;
    size_t ls;
    size_t le;
    size_t ts[4];
    size_t te[4];
    char want[BPK_NAME_FIELD];
    size_t i;

    if (text == NULL || name == NULL || out == NULL) return -1;
    for (i = 0; i < BPK_NAME_FIELD; i++) want[i] = 0;
    for (i = 0; i < BPK_NAME_FIELD && name[i] != 0; i++) want[i] = name[i];

    for (;;) {
        int r = next_line(text, len, &pos, &ls, &le);
        int n;
        size_t k;

        if (r < 0) return -1;
        if (r == 0) return -1;
        n = split_line(text, ls, le, ts, te, 4);
        if (n != 4) return -1;
        {
            char nm[BPK_NAME_FIELD];

            if (token_to_field(text, ts[0], te[0], nm) != 0) return -1;
            if (!fields_equal(nm, want)) continue;
            if (token_to_field(text, ts[0], te[0], out->name) != 0) return -1;
            if (token_to_field(text, ts[1], te[1], out->version) != 0) return -1;
        }
        if (te[2] - ts[2] != 64) return -1;
        for (k = 0; k < 32; k++) {
            int hi = hex_value(text[ts[2] + 2 * k]);
            int lo = hex_value(text[ts[2] + 2 * k + 1]);
            if (hi < 0 || lo < 0) return -1;
            out->digest[k] = (uint8_t)((hi << 4) | lo);
        }
        {
            uint64_t v = 0;
            size_t d;

            if (te[3] == ts[3] || te[3] - ts[3] > 10) return -1;
            for (d = ts[3]; d < te[3]; d++) {
                if (text[d] < '0' || text[d] > '9') return -1;
                v = v * 10 + (uint64_t)(text[d] - '0');
            }
            if (v > 0xFFFFFFFFu) return -1;
            out->size = (uint32_t)v;
        }
        return 0;
    }
}

static size_t put_text(char *out, size_t cap, size_t n, const char *s)
{
    size_t i;

    for (i = 0; s[i] != 0; i++) {
        if (n + 1 >= cap) return 0;
        out[n++] = s[i];
    }
    return n;
}

static size_t put_hex_digest(char *out, size_t cap, size_t n, const uint8_t d[32])
{
    static const char hex[] = "0123456789abcdef";
    size_t k;

    if (n + 64 + 1 >= cap) return 0;
    for (k = 0; k < 32; k++) {
        out[n++] = hex[d[k] >> 4];
        out[n++] = hex[d[k] & 0xF];
    }
    return n;
}

static size_t put_dec(char *out, size_t cap, size_t n, uint32_t v)
{
    char digits[10];
    size_t nd = 0;

    do {
        digits[nd++] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    if (n + nd + 1 >= cap) return 0;
    while (nd > 0) {
        out[n++] = digits[--nd];
    }
    return n;
}

size_t bpk_catalog_line(const char *name, const char *version, const uint8_t digest[32],
                        uint32_t size, char *out, size_t cap)
{
    size_t n = 0;

    if (!bpk_name_ok(name) || !bpk_name_ok(version) || out == NULL) return 0;
    n = put_text(out, cap, n, name);
    if (n == 0) return 0;
    if (n + 1 >= cap) return 0;
    out[n++] = ' ';
    n = put_text(out, cap, n, version);
    if (n == 0) return 0;
    if (n + 1 >= cap) return 0;
    out[n++] = ' ';
    n = put_hex_digest(out, cap, n, digest);
    if (n == 0) return 0;
    if (n + 1 >= cap) return 0;
    out[n++] = ' ';
    n = put_dec(out, cap, n, size);
    if (n == 0 || n + 1 >= cap) return 0;
    out[n++] = '\n';
    return n;
}

int bpk_registry_next(const char *text, size_t len, size_t *pos,
                      char pkg[BPK_NAME_FIELD], char ver[BPK_NAME_FIELD], char file[BPK_NAME_FIELD])
{
    size_t ls;
    size_t le;
    size_t ts[3];
    size_t te[3];
    int r;
    int n;

    if (text == NULL || pos == NULL) return -1;
    r = next_line(text, len, pos, &ls, &le);
    if (r <= 0) return r < 0 ? -1 : 0;
    n = split_line(text, ls, le, ts, te, 3);
    if (n != 3) return -1;
    if (token_to_field(text, ts[0], te[0], pkg) != 0) return -1;
    if (token_to_field(text, ts[1], te[1], ver) != 0) return -1;
    if (token_to_field(text, ts[2], te[2], file) != 0) return -1;
    return 1;
}

size_t bpk_registry_line(const char *pkg, const char *ver, const char *file, char *out, size_t cap)
{
    size_t n = 0;

    if (!bpk_name_ok(pkg) || !bpk_name_ok(ver) || !bpk_name_ok(file) || out == NULL) return 0;
    n = put_text(out, cap, n, pkg);
    if (n == 0 || n + 1 >= cap) return 0;
    out[n++] = ' ';
    n = put_text(out, cap, n, ver);
    if (n == 0 || n + 1 >= cap) return 0;
    out[n++] = ' ';
    n = put_text(out, cap, n, file);
    if (n == 0 || n + 1 >= cap) return 0;
    out[n++] = '\n';
    return n;
}
