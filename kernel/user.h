#ifndef BRIGHT_USER_H
#define BRIGHT_USER_H

/* User processes (ADR 0005): one ring-3 thread with a code page and a stack page. */

#include <stddef.h>
#include <stdint.h>

/* Creates a process whose code page starts with the given bytes (at most one page). Returns its thread index. */
size_t user_spawn(const uint8_t *code, size_t len);

/* If the current thread is a user process, stores its code page address and returns 1. */
int user_current_window(uint64_t *code_lo);

/* Built-in test programs (see user.c). */
extern const uint8_t user_prog_hello[];
extern const size_t user_prog_hello_len;
extern const uint8_t user_prog_fault[];
extern const size_t user_prog_fault_len;

#endif
