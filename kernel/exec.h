#ifndef BRIGHT_EXEC_H
#define BRIGHT_EXEC_H

/* Native executable loading (ADR 0010): BRX1 files from the volume become user processes. */

#include <stdint.h>

/*
 * Loads the named BRX1 file into a new process with arg as its argument (NULL for none).
 * Returns the thread index, or a negative errno: -2 (not found), -5 (I/O),
 * -7 (argument too long), -8 (not a valid executable), -22 (bad name).
 */
int user_exec(const char *name, const char *arg);

#endif
