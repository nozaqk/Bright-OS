/*
 * Pure line editor for the shell (ADR 0018). See shell_core.h.
 */

#include "shell_core.h"

void shell_line_init(struct shell_line *l)
{
    l->n = 0;
    l->buf[0] = '\0';
}

int shell_line_key(struct shell_line *l, char c, int *done)
{
    *done = 0;
    if (c == '\n') {
        *done = 1;
        return 0;
    }
    if (c == '\b') {
        if (l->n == 0) {
            return 0;
        }
        l->n--;
        l->buf[l->n] = '\0';
        return 1;
    }
    if (c < 32 || c > 126 || l->n >= SHELL_LINE_MAX) {
        return 0;
    }
    l->buf[l->n++] = c;
    l->buf[l->n] = '\0';
    return 1;
}
