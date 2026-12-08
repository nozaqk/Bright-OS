/*
 * Bright Kernel 0.0.2 — physical memory foundation (roadmap stage 3, ADR 0002).
 *
 * Scope: identify the OS, validate boot information (layout 2), validate the
 * normalized memory map, initialize the frame allocator, run its self-test,
 * then perform a controlled halt. Not implemented: virtual memory, heap,
 * interrupts, scheduler, drivers.
 */

#include <stddef.h>
#include <stdint.h>
#include <cpuid.h>

#include "../common/bootinfo.h"
#include "../common/memmap.h"
#include "../common/serial.h"
#include "../common/version.h"
#include "pmm.h"

_Static_assert(__builtin_offsetof(BrightBootInfo, stack_top) == BRIGHT_KERNEL_STACK_OFFSET,
               "BrightBootInfo.stack_top offset must match entry.S");
_Static_assert(sizeof(BrightMemRange) == 24, "BrightMemRange layout is part of boot-info v2");
_Static_assert(sizeof(BrightBootInfo) == 96, "BrightBootInfo layout 2 is 96 bytes");

#define MIB (1024ULL * 1024ULL)

__attribute__((noreturn)) static void halt_forever(void)
{
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

__attribute__((noreturn)) static void kpanic(const char *message)
{
    bright_serial_puts("KERNEL PANIC: ");
    bright_serial_puts(message);
    bright_serial_puts("\n");
    halt_forever();
}

static void put_dec(uint64_t value)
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

static void put_hex(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";
    int shift;

    bright_serial_puts("0x");
    for (shift = 60; shift >= 0; shift -= 4) {
        bright_serial_putc(digits[(value >> shift) & 0xF]);
    }
}

static void put_cpuid_chars(uint32_t reg)
{
    int i;

    for (i = 0; i < 4; i++) {
        char c = (char)((reg >> (8 * i)) & 0xFF);
        if (c != 0) {
            bright_serial_putc(c);
        }
    }
}

static void report_cpu(void)
{
    uint32_t eax, ebx, ecx, edx;
    uint32_t max_ext = 0;
    uint32_t leaf;

    if (!__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        bright_serial_puts("cpu: CPUID not supported\n");
        return;
    }
    bright_serial_puts("cpu vendor: ");
    put_cpuid_chars(ebx);
    put_cpuid_chars(edx);
    put_cpuid_chars(ecx);
    bright_serial_puts("\n");

    __get_cpuid(0x80000000u, &max_ext, &ebx, &ecx, &edx);
    if (max_ext < 0x80000004u) {
        bright_serial_puts("cpu brand: unavailable\n");
        return;
    }
    bright_serial_puts("cpu brand: ");
    for (leaf = 0x80000002u; leaf <= 0x80000004u; leaf++) {
        __get_cpuid(leaf, &eax, &ebx, &ecx, &edx);
        put_cpuid_chars(eax);
        put_cpuid_chars(ebx);
        put_cpuid_chars(ecx);
        put_cpuid_chars(edx);
    }
    bright_serial_puts("\n");
}

__attribute__((noreturn)) void kmain(const BrightBootInfo *info)
{
    const BrightMemRange *ranges;
    BrightPmm pmm;
    BrightPmmStats stats;
    uint64_t bitmap_phys;
    uint64_t bitmap_bytes;
    long tested;
    size_t n;
    int rc;

    bright_serial_init();
    bright_serial_puts("Bright OS ");
    put_dec(BRIGHT_OS_VERSION_MAJOR);
    bright_serial_puts(".");
    put_dec(BRIGHT_OS_VERSION_MINOR);
    bright_serial_puts(".");
    put_dec(BRIGHT_OS_VERSION_PATCH);
    bright_serial_puts(" kernel\n");

    if (info == NULL) {
        kpanic("no boot information");
    }
    if (info->magic != BRIGHT_BOOTINFO_MAGIC) {
        kpanic("boot information magic mismatch");
    }
    if (info->layout != BRIGHT_BOOTINFO_LAYOUT || info->size != sizeof(BrightBootInfo)) {
        kpanic("unsupported boot information layout");
    }
    if (info->kernel_load_addr != BRIGHT_KERNEL_LOAD_ADDR || info->kernel_size == 0) {
        kpanic("kernel image location invalid");
    }

    bright_serial_puts("boot info: OK (layout ");
    put_dec(info->layout);
    bright_serial_puts(", loader ");
    put_dec(info->os_major);
    bright_serial_puts(".");
    put_dec(info->os_minor);
    bright_serial_puts(".");
    put_dec(info->os_patch);
    bright_serial_puts(")\n");

    bright_serial_puts("kernel image: loaded at ");
    put_hex(info->kernel_load_addr);
    bright_serial_puts(", ");
    put_dec(info->kernel_size);
    bright_serial_puts(" bytes\n");

    report_cpu();

    /* Memory map: validate what the loader produced rather than trusting it. */
    if (info->ranges_addr == 0 || info->ranges_count == 0 ||
        info->range_size != sizeof(BrightMemRange)) {
        kpanic("memory map absent or malformed");
    }
    ranges = (const BrightMemRange *)(uintptr_t)info->ranges_addr;
    n = (size_t)info->ranges_count;
    if (bright_memmap_validate(ranges, n) != 0) {
        kpanic("memory map invariants violated");
    }

    bright_serial_puts("memory map: ");
    put_dec(n);
    bright_serial_puts(" ranges\n");

    /* Frame allocator. */
    if (bright_pmm_pick_bitmap(ranges, n, &bitmap_phys) != 0) {
        kpanic("no room for frame bitmap");
    }
    bitmap_bytes = bright_pmm_bitmap_bytes(ranges, n);
    rc = bright_pmm_init(&pmm, ranges, n, (uint8_t *)(uintptr_t)bitmap_phys,
                         bitmap_bytes, bitmap_phys);
    if (rc != BRIGHT_PMM_OK) {
        kpanic("frame allocator init failed");
    }
    bright_pmm_stats(&pmm, &stats);

    bright_serial_puts("frames: usable ");
    put_dec(stats.usable_frames * BRIGHT_PAGE_SIZE / MIB);
    bright_serial_puts(" MiB, free ");
    put_dec(stats.free_frames * BRIGHT_PAGE_SIZE / MIB);
    bright_serial_puts(" MiB, bitmap ");
    put_dec(bitmap_bytes);
    bright_serial_puts(" bytes at ");
    put_hex(bitmap_phys);
    bright_serial_puts("\n");

    tested = bright_pmm_selftest(&pmm);
    if (tested < 0) {
        kpanic("frame allocator self-test failed");
    }
    bright_serial_puts("pmm: self-test PASS (");
    put_dec((uint64_t)tested);
    bright_serial_puts(" frames)\n");

    bright_serial_puts("memory: total ");
    put_dec(info->mem_total_bytes / MIB);
    bright_serial_puts(" MiB, usable ");
    put_dec(info->mem_usable_bytes / MIB);
    bright_serial_puts(" MiB, map entries ");
    put_dec(info->mem_map_entries);
    bright_serial_puts("\n");

    bright_serial_puts("controlled halt: milestone 0.0.2 complete\n");
    halt_forever();
}
