#ifndef BRIGHT_APPS_CORE_H
#define BRIGHT_APPS_CORE_H

/*
 * Pure application helpers (ADR 0013): number formatting, the settings store, command
 * splitting and glyph lookup. No kernel headers, so the host unit tests build this file.
 */

#include <stddef.h>
#include <stdint.h>

/* Writes v in decimal into buf (NUL-terminated when cap > 0). Returns the length. */
size_t fmt_dec(uint64_t v, char *buf, size_t cap);

/* Copies src into buf (NUL-terminated when cap > 0), truncating. Returns the length copied. */
size_t fmt_copy(char *buf, size_t cap, const char *src);

#define SETTINGS_MAX      8
#define SETTINGS_KEY_MAX  15
#define SETTINGS_VAL_MAX  31

struct app_setting {
    char key[SETTINGS_KEY_MAX + 1];
    char val[SETTINGS_VAL_MAX + 1];
};

struct app_settings {
    uint32_t count;
    struct app_setting item[SETTINGS_MAX];
};

void settings_init(struct app_settings *s);

/*
 * Sets key to val, adding the key if new. Keys are 1..15 characters of [a-z0-9_];
 * values are 1..31 printable characters with no spaces or '='. Returns 0, or -1 if
 * the key or value is invalid or the store is full.
 */
int settings_set(struct app_settings *s, const char *key, const char *val);

/* Returns the value of key, or NULL if absent. */
const char *settings_get(const struct app_settings *s, const char *key);

/*
 * Loads "key=value" lines. Malformed lines are skipped. Returns the number of
 * settings stored after loading.
 */
int settings_parse(struct app_settings *s, const char *text, size_t n);

/*
 * Writes "key=value\n" lines. Returns the length, or 0 if buf is too small
 * (the output is then not NUL-terminated and must not be used).
 */
size_t settings_serialize(const struct app_settings *s, char *buf, size_t cap);

/*
 * Splits a command line into its first word (cmd) and the rest after one run of
 * spaces (arg). Leading and trailing spaces are ignored. Returns 0, or -1 if cmd
 * would be empty or either buffer is too small.
 */
int term_split(const char *line, char *cmd, size_t cmd_cap, char *arg, size_t arg_cap);

/* Glyph index for a character: 0..94 for ASCII 32..126, else the index of '?'. */
uint32_t text_glyph_index(char c);

/* Returns 1 if the pixel at column col (0 = leftmost, 0..7) of a glyph row is set. */
int text_bit(uint8_t row_bits, uint32_t col);

#endif
