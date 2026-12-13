/*
 * Pure disk-install logic (ADR 0020).
 */

#include "disk_core.h"

/* EFI System Partition type, mixed-endian as stored in a GPT entry. */
static const uint8_t TYPE_ESP[16] = {
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
    0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
};

/* Bright volume type: a project-specific value, not registered with any standard. */
static const uint8_t TYPE_VOL[16] = {
    'B', 'R', 'I', 'G', 'H', 'T', '-', 'V', 'O', 'L', 'U', 'M', 'E', '-', 'v', '1'
};

static size_t put_str(char *out, size_t cap, size_t at, const char *s)
{
    while (*s != '\0') {
        if (at + 1 >= cap) return 0;
        out[at++] = *s++;
    }
    return at;
}

static size_t put_dec(char *out, size_t cap, size_t at, uint64_t v)
{
    char digits[21];
    size_t nd = 0;

    do {
        digits[nd++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0 && nd < sizeof digits);
    while (nd > 0) {
        if (at + 1 >= cap) return 0;
        out[at++] = digits[--nd];
    }
    return at;
}

size_t disk_install_phrase(unsigned dk, const char *model, uint64_t sectors, char *out, size_t cap)
{
    size_t at;

    if (cap == 0) return 0;
    at = put_str(out, cap, 0, "erase disk ");
    if (at == 0) return 0;
    at = put_dec(out, cap, at, dk);
    if (at == 0) return 0;
    at = put_str(out, cap, at, " ");
    if (at == 0) return 0;
    at = put_str(out, cap, at, model);
    if (at == 0) return 0;
    at = put_str(out, cap, at, " ");
    if (at == 0) return 0;
    at = put_dec(out, cap, at, sectors);
    if (at == 0) return 0;
    out[at] = '\0';
    return at;
}

static char fold(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

int disk_confirm_matches(const char *input, const char *phrase)
{
    size_t a = 0;
    size_t b = 0;
    size_t ia = 0;
    size_t ib = 0;

    while (input[a] == ' ') a++;
    while (phrase[b] == ' ') b++;
    ia = a;
    ib = b;
    while (input[ia] != '\0') ia++;
    while (phrase[ib] != '\0') ib++;
    while (ia > a && input[ia - 1] == ' ') ia--;
    while (ib > b && phrase[ib - 1] == ' ') ib--;
    if (ia - a != ib - b) return 0;
    for (; a < ia; a++, b++) {
        if (fold(input[a]) != fold(phrase[b])) return 0;
    }
    return 1;
}

int disk_plan(uint64_t sectors, struct gpt_spec specs[2])
{
    size_t i;

    if (sectors < DISK_MIN_SECTORS) return -1;
    for (i = 0; i < 16; i++) {
        specs[0].type[i] = TYPE_ESP[i];
        specs[1].type[i] = TYPE_VOL[i];
    }
    specs[0].first = DISK_ESP_FIRST;
    specs[0].last = DISK_ESP_LAST;
    specs[0].name = "BRIGHT-ESP";
    specs[1].first = DISK_VOL_FIRST;
    specs[1].last = sectors - 34u;
    specs[1].name = "BRIGHT-VOL";
    return 0;
}

int disk_install_write_allowed(uint64_t sectors, uint64_t lba)
{
    if (sectors < DISK_MIN_SECTORS) return 0;
    if (lba <= 1u) return 1;
    if (lba >= 2u && lba <= 33u) return 1;
    if (lba >= sectors - 33u && lba <= sectors - 1u) return 1;
    return lba == DISK_VOL_FIRST;
}
