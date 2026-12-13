/*
 * Pure PS/2 scancode translation (ADR 0018). See ps2_core.h.
 */

#include "ps2_core.h"

#define SC_LSHIFT   0x2A
#define SC_RSHIFT   0x36
#define SC_CAPS     0x3A
#define SC_BACKSPC  0x0E
#define SC_ENTER    0x1C
#define SC_SPACE    0x39
#define SC_EXTENDED 0xE0
#define SC_RELEASE  0x80

/* Unshifted and shifted characters for the make codes 0x02..0x35 (0 = no character). */
static const char g_plain[64] = {
    0, 0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 0, 0,
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 0, 0, 'a', 's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/', 0, 0, 0, ' ', 0, 0, 0, 0, 0, 0
};

static const char g_shifted[64] = {
    0, 0, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', 0, 0,
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', 0, 0, 'A', 'S',
    'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
    'B', 'N', 'M', '<', '>', '?', 0, 0, 0, ' ', 0, 0, 0, 0, 0, 0
};

void ps2_state_init(struct ps2_state *st)
{
    st->shift = 0;
    st->caps = 0;
    st->prefix = 0;
}

static int is_letter(char c)
{
    return (c >= 'a' && c <= 'z');
}

int ps2_translate(struct ps2_state *st, uint8_t code, char *out)
{
    uint8_t make;
    int released;
    char c;

    if (st->prefix) {
        /* Extended keys (arrows, right control, ...) are not handled yet. */
        st->prefix = 0;
        return 0;
    }
    if (code == SC_EXTENDED) {
        st->prefix = 1;
        return 0;
    }

    released = (code & SC_RELEASE) != 0;
    make = (uint8_t)(code & ~SC_RELEASE);

    if (make == SC_LSHIFT || make == SC_RSHIFT) {
        st->shift = !released;
        return 0;
    }
    if (released) {
        return 0;
    }
    if (make == SC_CAPS) {
        st->caps = !st->caps;
        return 0;
    }
    if (make == SC_BACKSPC) {
        *out = '\b';
        return 1;
    }
    if (make == SC_ENTER) {
        *out = '\n';
        return 1;
    }
    if (make >= sizeof g_plain) {
        return 0;
    }

    c = st->shift ? g_shifted[make] : g_plain[make];
    if (c == 0) {
        return 0;
    }
    if (st->caps && is_letter(c)) {
        c = (char)(c - 'a' + 'A');
    } else if (st->caps && st->shift && c >= 'A' && c <= 'Z') {
        c = (char)(c - 'A' + 'a');
    }
    *out = c;
    return 1;
}
