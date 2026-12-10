#include "kprint.h"

#include "../common/serial.h"

void kputs(const char *s)
{
    bright_serial_puts(s);
}

uint64_t kprint_lock(void)
{
    uint64_t flags;

    __asm__ volatile("pushfq\n\tpopq %0\n\tcli" : "=r"(flags) : : "memory");
    return flags;
}

void kprint_unlock(uint64_t saved)
{
    if (saved & (1ULL << 9)) { /* IF was set before the lock */
        __asm__ volatile("sti" : : : "memory");
    }
}

void kput_dec(uint64_t value)
{
    char buf[21];
    int n = 0;

    do {
        buf[n++] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0);
    while (n > 0) {
        bright_serial_putc(buf[--n]);
    }
}

void kput_hex(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";
    int shift;

    bright_serial_puts("0x");
    for (shift = 60; shift >= 0; shift -= 4) {
        bright_serial_putc(digits[(value >> shift) & 0xF]);
    }
}

__attribute__((noreturn)) void halt_forever(void)
{
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

__attribute__((noreturn)) void kpanic(const char *message)
{
    bright_serial_puts("KERNEL PANIC: ");
    bright_serial_puts(message);
    bright_serial_puts("\n");
    halt_forever();
}
