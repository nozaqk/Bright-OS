#include "gdt.h"

#include <stdint.h>

/*
 * GDT and TSS (ADR 0004, ADR 0005). The kernel loads its own table, because the
 * firmware's sits in memory the kernel does not map. Entries 5 and 6 hold the TSS
 * descriptor, which is filled in at install time. The table is writable and
 * non-zero, so it stays out of .bss.
 */
static uint64_t gdt[7] = {
    0x0000000000000000ULL,  /* 0x00 null */
    0x00AF9A000000FFFFULL,  /* 0x08 kernel code: DPL 0, L=1 */
    0x00CF92000000FFFFULL,  /* 0x10 kernel data: DPL 0 */
    0x00AFFA000000FFFFULL,  /* 0x18 user code: DPL 3, L=1 (selector 0x1B) */
    0x00CFF2000000FFFFULL,  /* 0x20 user data: DPL 3 (selector 0x23) */
    0x0000000000000000ULL,  /* 0x28 TSS low, set at install */
    0x0000000000000000ULL,  /* 0x30 TSS high, set at install */
};

/* 64-bit task state segment. Only rsp0 and iomap_base are used. */
struct tss {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed));

_Static_assert(sizeof(struct tss) == 104, "64-bit TSS is 104 bytes");

static struct tss g_tss = { .iomap_base = 104 };

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

_Static_assert(BRIGHT_GDT_CODE64 == 1 * 8, "kernel code selector is GDT entry 1");
_Static_assert(BRIGHT_GDT_DATA == 2 * 8, "kernel data selector is GDT entry 2");
_Static_assert(BRIGHT_GDT_USER_CODE == (3 * 8 | 3), "user code selector is GDT entry 3, RPL 3");
_Static_assert(BRIGHT_GDT_USER_DATA == (4 * 8 | 3), "user data selector is GDT entry 4, RPL 3");
_Static_assert(BRIGHT_GDT_TSS == 5 * 8, "TSS selector is GDT entries 5-6");

void bright_gdt_install(void)
{
    uint64_t base = (uint64_t)(uintptr_t)&g_tss;
    uint32_t limit = (uint32_t)(sizeof(g_tss) - 1);
    struct gdt_ptr p;

    /* Available 64-bit TSS (type 0x9) with present bit: access byte 0x89. */
    gdt[5] = (uint64_t)(limit & 0xFFFF) |
             ((base & 0xFFFFFFULL) << 16) |
             (0x89ULL << 40) |
             ((uint64_t)((limit >> 16) & 0xF) << 48) |
             (((base >> 24) & 0xFFULL) << 56);
    gdt[6] = base >> 32;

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
        "movw %1, %%ax\n\t"
        "ltr %%ax\n\t"
        : : "m"(p), "i"((uint16_t)BRIGHT_GDT_TSS) : "rax", "memory");
}

void bright_gdt_set_kernel_stack(uint64_t top)
{
    g_tss.rsp0 = top;
}
