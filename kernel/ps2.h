#ifndef BRIGHT_PS2_H
#define BRIGHT_PS2_H

/*
 * Polled i8042 keyboard driver (ADR 0018). No interrupts: the shell polls. Ring 0 only.
 */

#include <stdint.h>

#include "ps2_core.h"

/*
 * Initialises the controller and the keyboard: disables both ports, flushes, sets the
 * configuration (translation to set 1 on, IRQs off), runs the controller and port self
 * tests, enables the keyboard port and resets the keyboard. Returns 0, or -1 on no response.
 */
int ps2_init(void);

/*
 * Reads pending bytes without blocking. Returns 1 and stores a character in *out when a key
 * press produces one, else 0. Mouse bytes are discarded.
 */
int ps2_poll(struct ps2_state *st, char *out);

#endif
