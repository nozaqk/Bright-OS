#include "gdt.h"

#include <stdint.h>

/*
 * Flat 64-bit GDT (ADR 0004). The kernel loads its own table rather than keep the
 * firmware's, because interrupt delivery reads CS from the GDT and the firmware
 * table sits in memory the kernel does not map. The table is const, so it is
 * placed in .rodata and mapped read-only.
 */
static const uint64_t gdt[3] = {
    0x0000000000000000ULL,  /* null */
    0x00AF9A000000FFFFULL,  /* code: present, DPL 0, execute/read, L=1 (64-bit) */
    0x00CF92000000FFFFULL,  /* data: present, DPL 0, read/write */
};

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

_Static_assert(BRIGHT_GDT_CODE64 == 1 * 8, "code selector must be GDT entry 1");
_Static_assert(BRIGHT_GDT_DATA == 2 * 8, "data selector must be GDT entry 2");

void bright_gdt_install(void)
{
    struct gdt_ptr p;

    p.limit = (uint16_t)(sizeof(gdt) - 1);
    p.base = (uint64_t)(uintptr_t)gdt;

    __asm__ volatile(
        "lgdt %0\n\t"
        "pushq $0x08\n\t"          /* new CS */
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n"
        "1:\n\t"
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%ss\n\t"
        "xorl %%eax, %%eax\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        : : "m"(p) : "rax", "memory");
}
