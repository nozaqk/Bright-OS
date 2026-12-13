#ifndef BRIGHT_SHELL_H
#define BRIGHT_SHELL_H

/*
 * Interactive shell over the PS/2 keyboard (ADR 0018). The shell runs as the "shell"
 * subject of the security policy. It returns when the user types "exit".
 */

#include "pmm.h"
#include "security_core.h"

/* Prints "shell: ready" and runs until "exit". If no keyboard answers, it prints a line and returns. */
void shell_run(const struct sec_policy *pol, const BrightPmm *pmm);

#endif
