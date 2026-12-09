#ifndef BRIGHT_ARCH_H
#define BRIGHT_ARCH_H

/* x86-64 control-register and MSR helpers used by paging and exception setup. */

#include <stdint.h>

#define BRIGHT_CR0_WP   (1ULL << 16)  /* supervisor honours read-only pages */
#define BRIGHT_MSR_EFER 0xC0000080u
#define BRIGHT_EFER_NXE (1ULL << 11)

static inline uint64_t read_cr0(void)
{
    uint64_t v;
    __asm__ volatile("movq %%cr0, %0" : "=r"(v));
    return v;
}

static inline void write_cr0(uint64_t v)
{
    __asm__ volatile("movq %0, %%cr0" : : "r"(v) : "memory");
}

static inline uint64_t read_cr2(void)
{
    uint64_t v;
    __asm__ volatile("movq %%cr2, %0" : "=r"(v));
    return v;
}

static inline void write_cr3(uint64_t v)
{
    __asm__ volatile("movq %0, %%cr3" : : "r"(v) : "memory");
}

static inline uint16_t read_cs(void)
{
    uint16_t v;
    __asm__ volatile("movw %%cs, %0" : "=r"(v));
    return v;
}

static inline uint64_t read_msr(uint32_t msr)
{
    uint32_t lo;
    uint32_t hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

static inline void write_msr(uint32_t msr, uint64_t v)
{
    __asm__ volatile("wrmsr" : : "c"(msr), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)));
}

#endif
