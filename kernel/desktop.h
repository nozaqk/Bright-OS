#ifndef BRIGHT_DESKTOP_H
#define BRIGHT_DESKTOP_H

#include "gfx.h"

/*
 * Runs the scripted desktop session (ADR 0012): background, taskbar, two windows,
 * focus change and hit testing, each checked by reading pixels back.
 * Returns 0 on success, 1 if the mode is too small (skipped), and -1 on a failed check.
 */
int desktop_session(const struct gfx_surface *s);

#endif
