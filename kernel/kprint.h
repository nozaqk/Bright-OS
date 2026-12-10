#ifndef BRIGHT_KPRINT_H
#define BRIGHT_KPRINT_H

#include <stdint.h>

void kput_dec(uint64_t value);
void kput_hex(uint64_t value);
void kputs(const char *s);

/*
 * Keeps one log line whole on the single CPU (ADR 0013): holds interrupts off so no
 * other thread prints in between the calls. Pass the returned value to kprint_unlock.
 */
uint64_t kprint_lock(void);
void kprint_unlock(uint64_t saved);
__attribute__((noreturn)) void halt_forever(void);
__attribute__((noreturn)) void kpanic(const char *message);

#endif
