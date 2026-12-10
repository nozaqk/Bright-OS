/*
 * Pure application helpers (ADR 0013). See apps_core.h.
 */

#include "apps_core.h"

size_t fmt_copy(char *buf, size_t cap, const char *src)
{
    size_t n = 0;

    if (cap == 0) {
        return 0;
    }
    while (src[n] != '\0' && n + 1 < cap) {
        buf[n] = src[n];
        n++;
    }
    buf[n] = '\0';
    return n;
}

size_t fmt_dec(uint64_t v, char *buf, size_t cap)
{
    char tmp[21];
    size_t len = 0;
    size_t i;

    do {
        tmp[len++] = (char)('0' + (v % 10));
        v /= 10;
    } while (v != 0);

    if (cap == 0) {
        return 0;
    }
    for (i = 0; i < len && i + 1 < cap; i++) {
        buf[i] = tmp[len - 1 - i];
    }
    buf[i] = '\0';
    return i;
}

void settings_init(struct app_settings *s)
{
    s->count = 0;
}

static int key_char_ok(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static int val_char_ok(char c)
{
    return c > ' ' && c < 127 && c != '=';
}

static int valid_key(const char *key)
{
    size_t n = 0;

    while (key[n] != '\0') {
        if (!key_char_ok(key[n]) || n >= SETTINGS_KEY_MAX) {
            return 0;
        }
        n++;
    }
    return n > 0;
}

static int valid_val(const char *val)
{
    size_t n = 0;

    while (val[n] != '\0') {
        if (!val_char_ok(val[n]) || n >= SETTINGS_VAL_MAX) {
            return 0;
        }
        n++;
    }
    return n > 0;
}

static int find_index(const struct app_settings *s, const char *key)
{
    uint32_t i;

    for (i = 0; i < s->count; i++) {
        size_t k = 0;
        while (s->item[i].key[k] == key[k] && key[k] != '\0') {
            k++;
        }
        if (s->item[i].key[k] == '\0' && key[k] == '\0') {
            return (int)i;
        }
    }
    return -1;
}

int settings_set(struct app_settings *s, const char *key, const char *val)
{
    int at;
    struct app_setting *it;

    if (!valid_key(key) || !valid_val(val)) {
        return -1;
    }
    at = find_index(s, key);
    if (at < 0) {
        if (s->count >= SETTINGS_MAX) {
            return -1;
        }
        at = (int)s->count++;
        fmt_copy(s->item[at].key, sizeof s->item[at].key, key);
    }
    it = &s->item[at];
    fmt_copy(it->val, sizeof it->val, val);
    return 0;
}

const char *settings_get(const struct app_settings *s, const char *key)
{
    int at = find_index(s, key);

    return at < 0 ? NULL : s->item[at].val;
}

int settings_parse(struct app_settings *s, const char *text, size_t n)
{
    size_t pos = 0;

    while (pos < n) {
        char key[SETTINGS_KEY_MAX + 2];
        char val[SETTINGS_VAL_MAX + 2];
        size_t kl = 0;
        size_t vl = 0;
        int ok = 1;

        /* Key up to '='. */
        while (pos < n && text[pos] != '=' && text[pos] != '\n') {
            if (kl >= sizeof key - 1) {
                ok = 0;
            } else {
                key[kl] = text[pos];
            }
            kl++;
            pos++;
        }
        if (pos >= n || text[pos] != '=') {
            ok = 0;
        } else {
            pos++;
        }
        /* Value up to newline. */
        while (pos < n && text[pos] != '\n') {
            if (vl >= sizeof val - 1) {
                ok = 0;
            } else {
                val[vl] = text[pos];
            }
            vl++;
            pos++;
        }
        if (pos < n && text[pos] == '\n') {
            pos++;
        }
        if (ok && kl > 0 && kl <= SETTINGS_KEY_MAX && vl > 0 && vl <= SETTINGS_VAL_MAX) {
            key[kl] = '\0';
            val[vl] = '\0';
            (void)settings_set(s, key, val);
        }
    }
    return (int)s->count;
}

size_t settings_serialize(const struct app_settings *s, char *buf, size_t cap)
{
    size_t len = 0;
    uint32_t i;

    for (i = 0; i < s->count; i++) {
        const struct app_setting *it = &s->item[i];
        size_t k;
        size_t v;

        for (k = 0; it->key[k] != '\0'; k++) {
            if (len + 1 >= cap) return 0;
            buf[len++] = it->key[k];
        }
        if (len + 1 >= cap) return 0;
        buf[len++] = '=';
        for (v = 0; it->val[v] != '\0'; v++) {
            if (len + 1 >= cap) return 0;
            buf[len++] = it->val[v];
        }
        if (len + 1 >= cap) return 0;
        buf[len++] = '\n';
    }
    if (len >= cap) return 0;
    buf[len] = '\0';
    return len;
}

int term_split(const char *line, char *cmd, size_t cmd_cap, char *arg, size_t arg_cap)
{
    size_t i = 0;
    size_t c = 0;
    size_t a = 0;

    while (line[i] == ' ') i++;
    while (line[i] != '\0' && line[i] != ' ') {
        if (c + 1 >= cmd_cap) return -1;
        cmd[c++] = line[i++];
    }
    if (c == 0) return -1;
    cmd[c] = '\0';

    while (line[i] == ' ') i++;
    while (line[i] != '\0') {
        if (a + 1 >= arg_cap) return -1;
        arg[a++] = line[i++];
    }
    /* Trailing spaces are not part of the argument. */
    while (a > 0 && arg[a - 1] == ' ') a--;
    arg[a] = '\0';
    return 0;
}

static const char g_glyph_chars[] =
    " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";

uint32_t text_glyph_index(char c)
{
    uint32_t i;

    for (i = 0; i < 95; i++) {
        if (g_glyph_chars[i] == c) {
            return i;
        }
    }
    for (i = 0; i < 95; i++) {
        if (g_glyph_chars[i] == '?') {
            return i;
        }
    }
    return 0;
}

int text_bit(uint8_t row_bits, uint32_t col)
{
    return col < 8 && ((row_bits >> (7 - col)) & 1u) != 0;
}
