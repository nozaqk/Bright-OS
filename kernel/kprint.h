#ifndef BRIGHT_KPRINT_H
#define BRIGHT_KPRINT_H

#include <stdint.h>

void kput_dec(uint64_t value);
void kput_hex(uint64_t value);
void kputs(const char *s);
__attribute__((noreturn)) void halt_forever(void);
__attribute__((noreturn)) void kpanic(const char *message);

#endif
