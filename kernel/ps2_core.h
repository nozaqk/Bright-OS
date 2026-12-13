#ifndef BRIGHT_PS2_CORE_H
#define BRIGHT_PS2_CORE_H

/*
 * Pure PS/2 scancode translation (ADR 0018): scan code set 1 as delivered by the i8042
 * controller with translation enabled, US layout, shift and caps lock. No kernel headers.
 */

#include <stdint.h>

struct ps2_state {
    int shift;   /* a shift key is held */
    int caps;    /* caps lock is on */
    int prefix;  /* the previous byte was 0xE0 (extended key) */
};

void ps2_state_init(struct ps2_state *st);

/*
 * Feeds one scan code. Returns 1 and stores the character in *out if it produces one
 * (printable ASCII, '\b' for backspace, '\n' for enter), else 0.
 */
int ps2_translate(struct ps2_state *st, uint8_t code, char *out);

#endif
