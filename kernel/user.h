#ifndef BRIGHT_USER_H
#define BRIGHT_USER_H

/* User processes (ADR 0005, ADR 0006): ring-3 threads with a code page and a stack page. */

#include <stddef.h>
#include <stdint.h>

#define USER_HANDLES 2  /* endpoint capabilities per process (ADR 0006) */

/* Creates a process with no endpoint handles and no service. Returns its thread index. */
size_t user_spawn(const uint8_t *code, size_t len);

/*
 * Creates a process. code is at most one page and is copied to the code page.
 * handles[i] is the endpoint granted as handle i, or -1. service is the service
 * table index that restarts this process on failure, or -1.
 */
size_t user_spawn_ex(const uint8_t *code, size_t len, const int handles[USER_HANDLES], int service);

/* If the current thread is a user process, stores its window [lo, hi) and returns 1. */
int user_current_window(uint64_t *lo, uint64_t *hi);

/* Resolves handle for the current process. Returns 1 and the endpoint, or 0. */
int user_current_handle(uint64_t handle, size_t *endpoint);

/*
 * Ends the current process with status: notifies its service (which may restart
 * it) and switches to another thread. Returns the frame to resume.
 */
uint64_t *user_end_current(uint64_t *frame, uint64_t status);

/* Built-in test programs (see user.c). */
extern const uint8_t user_prog_hello[];
extern const size_t user_prog_hello_len;
extern const uint8_t user_prog_fault[];
extern const size_t user_prog_fault_len;

#endif
