#ifndef BRIGHT_SHELL_CORE_H
#define BRIGHT_SHELL_CORE_H

/* Pure line editor for the shell (ADR 0018). No kernel headers. */

#include <stddef.h>

#define SHELL_LINE_MAX 127

struct shell_line {
    size_t n;
    char buf[SHELL_LINE_MAX + 1];
};

void shell_line_init(struct shell_line *l);

/*
 * Applies one character. '\b' deletes the last character; '\n' ends the line (*done = 1).
 * Printable ASCII is appended up to SHELL_LINE_MAX characters; other input is ignored.
 * Returns 1 if the line changed (so the caller can echo), else 0.
 */
int shell_line_key(struct shell_line *l, char c, int *done);

#endif
