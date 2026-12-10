#ifndef BRIGHT_DESKTOP_H
#define BRIGHT_DESKTOP_H

#include "apps.h"
#include "security_core.h"
#include "gfx.h"

/*
 * Runs the scripted desktop session (ADR 0012, ADR 0013): background, taskbar, four
 * application windows with text, focus change and hit testing, each checked by reading
 * pixels back. The terminal script may change the settings. Returns 0 on success, 1 if
 * the mode is too small or has no 32-bit format (skipped), and -1 on a failed check.
 */
int desktop_session(const struct gfx_surface *s, const struct app_facts *facts,
                    struct app_settings *settings, const struct sec_policy *policy);

#endif
