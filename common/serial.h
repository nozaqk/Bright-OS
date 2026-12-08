#ifndef BRIGHT_SERIAL_H
#define BRIGHT_SERIAL_H

/* Minimal polled 16550 UART driver for COM1, shared by Bright Boot and the kernel. */

#include <stdint.h>

#define BRIGHT_COM1 0x3F8

static inline void bright_outb(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t bright_inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void bright_serial_init(void)
{
    bright_outb(BRIGHT_COM1 + 1, 0x00); /* disable interrupts */
    bright_outb(BRIGHT_COM1 + 3, 0x80); /* enable DLAB */
    bright_outb(BRIGHT_COM1 + 0, 0x01); /* divisor 1 = 115200 baud */
    bright_outb(BRIGHT_COM1 + 1, 0x00);
    bright_outb(BRIGHT_COM1 + 3, 0x03); /* 8 bits, no parity, one stop */
    bright_outb(BRIGHT_COM1 + 2, 0xC7); /* enable and clear FIFO */
    bright_outb(BRIGHT_COM1 + 4, 0x0B); /* RTS/DSR set */
}

static inline void bright_serial_putc(char c)
{
    while ((bright_inb(BRIGHT_COM1 + 5) & 0x20) == 0) {
        /* wait for transmit holding register empty */
    }
    bright_outb(BRIGHT_COM1, (uint8_t)c);
}

static inline void bright_serial_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            bright_serial_putc('\r');
        }
        bright_serial_putc(*s++);
    }
}

#endif
