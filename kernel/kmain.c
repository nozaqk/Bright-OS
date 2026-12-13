/*
 * Bright Kernel 0.0.4 — frame allocator (stage 3, ADR 0002), kernel-owned page
 * tables with W^X (ADR 0003), and LAPIC timer, IRQ dispatch and round-robin
 * threads (stage 4, ADR 0004).
 *
 * Not implemented: heap, drivers beyond the LAPIC and PIT, higher-half kernel,
 * user mode, IST stacks for double faults.
 */

#include <stddef.h>
#include <stdint.h>
#include <cpuid.h>

#include "../common/bootinfo.h"
#include "../common/memmap.h"
#include "../common/serial.h"
#include "../common/version.h"
#include "arch.h"
#include "exceptions.h"
#include "gdt.h"
#include "kprint.h"
#include "lapic.h"
#include "paging.h"
#include "user.h"
#include "pmm.h"
#include "sched.h"
#include "hal.h"
#include "pci.h"
#include "virtio_rng.h"
#include "block.h"
#include "fs.h"
#include "net.h"
#include "exec.h"
#include "sched_core.h"
#include "tools.h"
#include "pkg.h"
#include "gfx.h"
#include "desktop.h"
#include "shell.h"
#include "apps.h"
#include "security.h"
#include "install.h"
#include "install_disk.h"
#include "ahci.h"
#include "../common/devpath_core.h"
#include "gpt.h"
#include "user.h"
#include "service.h"

_Static_assert(__builtin_offsetof(BrightBootInfo, stack_top) == BRIGHT_KERNEL_STACK_OFFSET,
               "BrightBootInfo.stack_top offset must match entry.S");
_Static_assert(sizeof(BrightMemRange) == 24, "BrightMemRange layout is part of boot-info v2");
_Static_assert(sizeof(BrightBootInfo) == 144, "BrightBootInfo layout 4 is 144 bytes");

#define MIB (1024ULL * 1024ULL)
#define PAGE 4096ULL

/* Symbols from kernel.ld. */
extern char __image_start[];
extern char __text_end[];
extern char __rodata_end[];
extern char __image_end[];

static void report_cpu(void)
{
    uint32_t eax, ebx, ecx, edx;
    uint32_t max_ext = 0;
    uint32_t leaf;

    if (!__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        kputs("cpu: CPUID not supported\n");
        return;
    }
    kputs("cpu vendor: ");
    for (leaf = 0; leaf < 3; leaf++) {
        uint32_t reg = leaf == 0 ? ebx : (leaf == 1 ? edx : ecx);
        int i;
        for (i = 0; i < 4; i++) {
            char c = (char)((reg >> (8 * i)) & 0xFF);
            if (c != 0) bright_serial_putc(c);
        }
    }
    kputs("\n");

    __get_cpuid(0x80000000u, &max_ext, &ebx, &ecx, &edx);
    if (max_ext < 0x80000004u) {
        kputs("cpu brand: unavailable\n");
        return;
    }
    kputs("cpu brand: ");
    for (leaf = 0x80000002u; leaf <= 0x80000004u; leaf++) {
        int i;
        __get_cpuid(leaf, &eax, &ebx, &ecx, &edx);
        uint32_t regs[4] = { eax, ebx, ecx, edx };
        for (i = 0; i < 16; i++) {
            char c = (char)((regs[i / 4] >> (8 * (i % 4))) & 0xFF);
            if (c != 0) bright_serial_putc(c);
        }
    }
    kputs("\n");
}

static int cpu_has_nx(void)
{
    uint32_t eax, ebx, ecx, edx;
    uint32_t max_ext = 0;

    __get_cpuid(0x80000000u, &max_ext, &ebx, &ecx, &edx);
    if (max_ext < 0x80000001u) {
        return 0;
    }
    __get_cpuid(0x80000001u, &eax, &ebx, &ecx, &edx);
    return (edx >> 20) & 1;
}

static int pmm_alloc_cb(void *cookie, uint64_t *phys)
{
    return bright_pmm_alloc_frame((BrightPmm *)cookie, phys) == BRIGHT_PMM_OK ? 0 : -1;
}

/* Table frames are identity-addressable under both firmware and kernel tables. */
static void *identity_to_ptr(void *cookie, uint64_t phys)
{
    (void)cookie;
    return (void *)(uintptr_t)phys;
}

static void map_or_die(BrightPageTables *t, uint64_t va, uint64_t pa, uint64_t len, uint64_t flags)
{
    if (len == 0) {
        return;
    }
    if (bright_paging_map(t, va, pa, len, flags) != BRIGHT_PAGING_OK) {
        kpanic("page table mapping failed");
    }
}

/*
 * Identity-maps every RAM range (not reserved or bad) as RW NX, except the
 * kernel image, which is mapped section by section below.
 */
/*
 * True if [base, base + len) touches a range the kernel maps as memory. Reserved and
 * bad ranges are never mapped by map_memory_map, so they cannot conflict.
 */
static int fb_overlaps_ram(const BrightMemRange *r, size_t n, uint64_t base, uint64_t len)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (r[i].type == BRIGHT_MEM_RESERVED || r[i].type == BRIGHT_MEM_BAD) {
            continue;
        }
        if (base < r[i].base + r[i].length && r[i].base < base + len) {
            return 1;
        }
    }
    return 0;
}

static void map_memory_map(BrightPageTables *t, const BrightMemRange *r, size_t n,
                           uint64_t img_start, uint64_t img_end)
{
    size_t i;
    const uint64_t flags = BRIGHT_PTE_WRITE | BRIGHT_PTE_NX;

    for (i = 0; i < n; i++) {
        uint64_t start = r[i].base;
        uint64_t end = r[i].base + r[i].length;

        /* Firmware and MMIO are not identity-mapped as RAM; device pages are mapped on demand. */
        if (r[i].type == BRIGHT_MEM_RESERVED || r[i].type == BRIGHT_MEM_BAD) {
            continue;
        }
        if (start < img_end && end > img_start) {
            if (start < img_start) map_or_die(t, start, start, img_start - start, flags);
            if (end > img_end) map_or_die(t, img_end, img_end, end - img_end, flags);
        } else {
            map_or_die(t, start, start, end - start, flags);
        }
    }
}

/* Runs a tool from the volume and waits for it to exit (ADR 0010). */
static void run_tool(const char *name, const char *arg)
{
    int t = user_exec(name, arg);
    uint64_t spins;

    if (t == -2) {
        kputs("exec: ");
        kputs(name);
        kputs(": not found\n");
        return;
    }
    if (t < 0) {
        kputs("exec: ");
        kputs(name);
        kputs(": failed\n");
        return;
    }
    for (spins = 0; sched_thread_state((size_t)t) != SCHED_STATE_EXITED; spins++) {
        if (spins > 100000000ULL) {
            kpanic("tools: program did not exit");
        }
        sched_yield();
    }
}

/* SATA (ADR 0019, ADR 0021): map every AHCI controller, bind its disks, self-test each disk. */
static void sata_bringup(BrightPageTables *t)
{
    struct pci_dev sd[PCI_MAX_DEVICES];
    uint64_t mapped[2 * PCI_MAX_DEVICES];   /* pages already mapped for controller registers */
    size_t nm = 0;
    size_t nsd = pci_scan(sd, PCI_MAX_DEVICES);
    size_t k;
    size_t m;
    int dk;
    int count;

    for (k = 0; k < nsd; k++) {
        uint64_t abar;
        uint64_t page;
        int ok = 1;

        if (sd[k].class_code != 0x01u || sd[k].subclass != 0x06u || sd[k].prog_if != 0x01u) continue;
        abar = (uint64_t)(sd[k].bar[5] & 0xFFFFF000u);
        if (abar == 0) continue;
        kputs("sata: controller at dev ");
        kput_dec(sd[k].dev);
        kputs(" registers ");
        kput_hex(abar);
        kputs("\n");
        /* Map the register pages one by one; a page shared with an earlier controller is reused. */
        for (page = abar; page < abar + 0x2000u && ok; page += 0x1000u) {
            int known = 0;

            for (m = 0; m < nm; m++) {
                if (mapped[m] == page) known = 1;
            }
            if (known) continue;
            if (bright_paging_map(t, page, page, 0x1000u,
                                  BRIGHT_PTE_WRITE | BRIGHT_PTE_NX | BRIGHT_PTE_PCD | BRIGHT_PTE_PWT) !=
                BRIGHT_PAGING_OK) {
                ok = 0;
            } else {
                mapped[nm++] = page;
            }
        }
        if (!ok) {
            kputs("sata: cannot map controller registers, controller skipped\n");
            continue;
        }
        (void)ahci_init(&sd[k]);
    }

    count = ahci_disk_count();
    if (count == 0) {
        kputs("sata: no SATA disk found\n");
        return;
    }
    for (dk = 0; dk < count; dk++) {
        kputs("sata: disk ");
        kput_dec((uint64_t)dk);
        kputs(" ");
        kputs(ahci_model(dk));
        kputs(", capacity ");
        kput_dec(ahci_capacity(dk));
        kputs(" sectors\n");
        if (disk_selftest(dk) == -1) {
            kpanic("sata: disk self-test failed");
        }
    }
}

__attribute__((noreturn)) void kmain(const BrightBootInfo *info)
{
    const BrightMemRange *ranges;
    BrightPmm pmm;
    BrightPmmStats stats;
    BrightPageTables pt;
    int fb_mapped = 0;
    struct sec_policy policy;
    struct sys_record sysrec;
    uint64_t bitmap_phys;
    uint64_t bitmap_bytes;
    uint64_t idt_frame;
    uint64_t img_start = (uint64_t)(uintptr_t)__image_start;
    uint64_t img_text_end = (uint64_t)(uintptr_t)__text_end;
    uint64_t img_rodata_end = (uint64_t)(uintptr_t)__rodata_end;
    uint64_t img_end = (uint64_t)(uintptr_t)__image_end;
    uint64_t pa;
    uint64_t fl;
    uint64_t frame;
    long tested;
    size_t n;
    int rc;
    uint64_t lapic_base;
    uint64_t idtr_frame;
    uint32_t counts_10ms;
    uint32_t tick_counts;
    uint64_t t0;
    uint64_t elapsed;
    uint64_t spins;
    size_t thread_a;
    size_t thread_b;

    bright_serial_init();
    kputs("Bright OS ");
    kput_dec(BRIGHT_OS_VERSION_MAJOR);
    kputs(".");
    kput_dec(BRIGHT_OS_VERSION_MINOR);
    kputs(".");
    kput_dec(BRIGHT_OS_VERSION_PATCH);
    kputs(" kernel\n");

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
    if (img_start != BRIGHT_KERNEL_LOAD_ADDR || img_text_end <= img_start ||
        img_rodata_end < img_text_end || img_end < img_rodata_end) {
        kpanic("kernel image sections out of order");
    }

    kputs("boot info: OK (layout ");
    kput_dec(info->layout);
    kputs(", loader ");
    kput_dec(info->os_major);
    kputs(".");
    kput_dec(info->os_minor);
    kputs(".");
    kput_dec(info->os_patch);
    kputs(")\n");

    kputs("kernel image: loaded at ");
    kput_hex(info->kernel_load_addr);
    kputs(", ");
    kput_dec(info->kernel_size);
    kputs(" bytes\n");

    report_cpu();

    if (info->ranges_addr == 0 || info->ranges_count == 0 ||
        info->range_size != sizeof(BrightMemRange)) {
        kpanic("memory map absent or malformed");
    }
    ranges = (const BrightMemRange *)(uintptr_t)info->ranges_addr;
    n = (size_t)info->ranges_count;
    if (bright_memmap_validate(ranges, n) != 0) {
        kpanic("memory map invariants violated");
    }

    kputs("memory map: ");
    kput_dec(n);
    kputs(" ranges\n");

    /* Frame allocator (ADR 0002). The self-test must run before any other allocation. */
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

    kputs("frames: usable ");
    kput_dec(stats.usable_frames * PAGE / MIB);
    kputs(" MiB, free ");
    kput_dec(stats.free_frames * PAGE / MIB);
    kputs(" MiB, bitmap ");
    kput_dec(bitmap_bytes);
    kputs(" bytes at ");
    kput_hex(bitmap_phys);
    kputs("\n");

    tested = bright_pmm_selftest(&pmm);
    if (tested < 0) {
        kpanic("frame allocator self-test failed");
    }
    kputs("pmm: self-test PASS (");
    kput_dec((uint64_t)tested);
    kputs(" frames)\n");

    kputs("memory: total ");
    kput_dec(info->mem_total_bytes / MIB);
    kputs(" MiB, usable ");
    kput_dec(info->mem_usable_bytes / MIB);
    kputs(" MiB, map entries ");
    kput_dec(info->mem_map_entries);
    kputs("\n");

    /* Protections (ADR 0003): NX needs EFER.NXE, and CR0.WP makes read-only
     * pages fault for supervisor writes too, which the fault test relies on. */
    if (!cpu_has_nx()) {
        kpanic("NX not supported: W^X cannot be enforced");
    }
    write_msr(BRIGHT_MSR_EFER, read_msr(BRIGHT_MSR_EFER) | BRIGHT_EFER_NXE);
    write_cr0(read_cr0() | BRIGHT_CR0_WP);

    /* Kernel-owned GDT: the firmware's GDT lives in memory the kernel does not map. */
    bright_gdt_install();
    kputs("gdt: kernel and user segments, TSS loaded\n");

    /* Exception handlers, so a fault is reported instead of a silent reset. */
    if (pmm_alloc_cb(&pmm, &idt_frame) != 0 || pmm_alloc_cb(&pmm, &idtr_frame) != 0) {
        kpanic("no frames for IDT");
    }
    bright_exceptions_install(idt_frame, idtr_frame);

    /* Kernel-owned page tables. */
    if (bright_paging_init(&pt, pmm_alloc_cb, identity_to_ptr, &pmm) != BRIGHT_PAGING_OK) {
        kpanic("page table root allocation failed");
    }
    map_memory_map(&pt, ranges, n, img_start, img_end);
    map_or_die(&pt, img_start, img_start, img_text_end - img_start, 0);                 /* text: RX */
    map_or_die(&pt, img_text_end, img_text_end, img_rodata_end - img_text_end,
               BRIGHT_PTE_NX);                                                          /* rodata: R NX */
    map_or_die(&pt, img_rodata_end, img_rodata_end, img_end - img_rodata_end,
               BRIGHT_PTE_WRITE | BRIGHT_PTE_NX);                                       /* data: RW NX */

    /* Local APIC registers: one uncached page (ADR 0004). */
    lapic_base = lapic_base_address();
    if (lapic_base == 0 || (lapic_base & (PAGE - 1)) != 0) {
        kpanic("LAPIC base address invalid");
    }
    map_or_die(&pt, lapic_base, lapic_base, PAGE,
               BRIGHT_PTE_WRITE | BRIGHT_PTE_NX | BRIGHT_PTE_PCD | BRIGHT_PTE_PWT);

    /* Framebuffer (ADR 0012): uncached RW NX, mapped only if it lies outside RAM. */
    if (info->fb_base != 0 && info->fb_format != BRIGHT_FB_NONE) {
        uint64_t fb_len = (info->fb_size + PAGE - 1) & ~(uint64_t)(PAGE - 1);
        if ((info->fb_base & (PAGE - 1)) != 0 || fb_len == 0 ||
            fb_overlaps_ram(ranges, n, info->fb_base, fb_len)) {
            kputs("desktop: framebuffer not usable (unaligned or inside RAM), skipped\n");
        } else {
            map_or_die(&pt, info->fb_base, info->fb_base, fb_len,
                       BRIGHT_PTE_WRITE | BRIGHT_PTE_NX | BRIGHT_PTE_PCD | BRIGHT_PTE_PWT);
            fb_mapped = 1;
        }
    } else {
        kputs("desktop: no framebuffer reported by firmware\n");
    }

    write_cr3(pt.root_phys);

    /* Check the permissions the page tables now enforce. */
    if (bright_paging_translate(&pt, img_start, &pa, &fl) != BRIGHT_PAGING_OK ||
        pa != img_start || (fl & BRIGHT_PTE_WRITE) || (fl & BRIGHT_PTE_NX)) {
        kpanic("text mapping is not RX");
    }
    if (bright_paging_translate(&pt, img_text_end, &pa, &fl) != BRIGHT_PAGING_OK ||
        (fl & BRIGHT_PTE_WRITE) || !(fl & BRIGHT_PTE_NX)) {
        kpanic("rodata mapping is not R NX");
    }
    if (bright_paging_translate(&pt, img_rodata_end, &pa, &fl) != BRIGHT_PAGING_OK ||
        !(fl & BRIGHT_PTE_WRITE) || !(fl & BRIGHT_PTE_NX)) {
        kpanic("data mapping is not RW NX");
    }
    kputs("paging: kernel tables active (");
    kput_dec(pt.tables);
    kputs(" tables)\n");

    /* Read/write through the new mapping on a frame the allocator hands out. */
    if (pmm_alloc_cb(&pmm, &frame) != 0) {
        kpanic("no frame for read/write check");
    }
    {
        volatile uint64_t *p = (volatile uint64_t *)(uintptr_t)frame;
        p[0] = 0x4252494748544F53ULL; /* "BRIGHTOS" */
        p[1] = ~p[0];
        if (p[0] != 0x4252494748544F53ULL || p[1] != ~0x4252494748544F53ULL) {
            kpanic("read/write check failed");
        }
    }
    if (bright_pmm_free_frame(&pmm, frame) != BRIGHT_PMM_OK) {
        kpanic("could not free read/write check frame");
    }
    kputs("paging: read/write check PASS\n");

    /* Devices (ADR 0007): enumerate PCI bus 0, bind drivers, run the entropy self-test. */
    hal_init(&pmm);
    {
        struct pci_dev devs[PCI_MAX_DEVICES];
        size_t nd = pci_scan(devs, PCI_MAX_DEVICES);
        size_t i;

        kputs("pci: ");
        kput_dec(nd);
        kputs(" functions on bus 0\n");
        for (i = 0; i < nd; i++) {
            kputs("pci: bus 0 dev ");
            kput_dec(devs[i].dev);
            kputs(" fn ");
            kput_dec(devs[i].fn);
            kputs(" vendor ");
            kput_hex(devs[i].vendor);
            kputs(" device ");
            kput_hex(devs[i].device);
            kputs(" class ");
            kput_hex(devs[i].class_code);
            kputs("\n");
        }
        if (hal_probe_pci(devs, nd) == 0) {
            kpanic("no driver bound (virtio-rng and virtio-blk expected)");
        }
        if (virtio_rng_selftest() != 0) {
            kpanic("virtio-rng self-test failed");
        }
    }

    /* Storage (ADR 0008): capacity, mount or format, then the filesystem self-test. */
    {
        uint64_t sectors = block_capacity();

        if (sectors == 0) {
            kpanic("no block device bound (virtio-blk expected)");
        }
        kputs("block: capacity ");
        kput_dec(sectors);
        kputs(" sectors\n");
        if (bfs_mount() == 0) {
            kputs("fs: mounted generation ");
            kput_dec(bfs_generation());
            kputs("\n");
        } else {
            if (bfs_format() != 0) {
                kpanic("fs: format failed");
            }
            kputs("fs: formatted new volume, generation ");
            kput_dec(bfs_generation());
            kputs("\n");
        }
        if (bfs_selftest() != 0) {
            kpanic("fs: self-test failed");
        }
    }

    /* Boot device (ADR 0022): the loader's description of the medium the kernel came from. */
    installdisk_set_boot(info->boot_device_kind, info->boot_pci_dev, info->boot_pci_fn,
                         info->boot_sata_port);
    kputs("boot device: ");
    if (info->boot_device_kind == BRIGHT_BOOTDEV_SATA) {
        kputs("sata, pci ");
        kput_dec(info->boot_pci_dev);
        kputs(".");
        kput_dec(info->boot_pci_fn);
        kputs(" port ");
        kput_dec(info->boot_sata_port);
        kputs("\n");
    } else if (info->boot_device_kind == BRIGHT_BOOTDEV_OTHER) {
        kputs("not sata\n");
    } else {
        kputs("unknown\n");
    }

    /* Real disks (ADR 0019): SATA through AHCI, the GPT, and a self-test inside BRIGHT-TEST. */
    sata_bringup(&pt);

    /* Installer (ADR 0017): system record on the volume; first boot or normal boot. */
    if (install_boot(&sysrec) == SYS_ACT_RECOVERY) {
        kputs("installer: recovery mode, no system changes this boot\n");
    }

    /* Network (ADR 0009): read the MAC, then resolve the gateway over ARP. */
    {
        uint8_t mac[6];
        uint8_t local_ip[4] = { 10, 0, 2, 15 };
        uint8_t gw[4] = { 10, 0, 2, 2 };
        uint8_t gw_mac[6];

        if (net_init() != 0) {
            kpanic("no network device bound (virtio-net expected)");
        }
        net_mac(mac);
        kputs("net: mac ");
        net_print_mac(mac);
        kputs(" ip ");
        net_print_ip(local_ip);
        kputs("\n");
        if (net_resolve(gw, gw_mac) != 0) {
            kpanic("net: gateway did not answer ARP");
        }
        kputs("arp: ");
        net_print_ip(gw);
        kputs(" is at ");
        net_print_mac(gw_mac);
        kputs("\n");
        kputs("net: ARP resolution PASS\n");
    }

    /* Timer: mask the legacy PIC, enable the LAPIC, calibrate against the PIT. */
    lapic_mask_legacy_pic();
    lapic_enable(lapic_base);
    counts_10ms = lapic_calibrate_10ms(lapic_base);
    if (counts_10ms < 100) {
        kpanic("LAPIC timer calibration too small");
    }
    tick_counts = counts_10ms / 10; /* 1 ms period */
    kputs("lapic: timer calibrated, ");
    kput_dec(counts_10ms);
    kputs(" counts per 10 ms, base ");
    kput_hex(lapic_base);
    kputs("\n");

    /* Scheduler: thread 0 is this boot context, thread 1 idles, then two counters. */
    sched_init(&pt, &pmm, lapic_base);
    thread_a = sched_spawn(sched_thread_a);
    thread_b = sched_spawn(sched_thread_b);
    kputs("sched: threads ready (");
    kput_dec(g_kstate.count);
    kputs(")\n");

    lapic_start_periodic(lapic_base, tick_counts);
    __asm__ volatile("sti" : : : "memory");

    /* Sleep test: sched_sleep(50) must wait for at least 50 timer ticks. */
    t0 = g_kstate.ticks;
    sched_sleep(50);
    elapsed = g_kstate.ticks - t0;
    if (elapsed < 50) {
        kpanic("sched: sleep returned early");
    }
    kputs("sched: sleep 50 ticks PASS (elapsed ");
    kput_dec(elapsed);
    kputs(" ticks)\n");

    /* Round robin: both counter threads must run while this thread yields. */
    for (spins = 0; g_kstate.counters[0] == 0 || g_kstate.counters[1] == 0; spins++) {
        if (spins > 100000000ULL) {
            kpanic("sched: counter threads did not both run");
        }
        sched_yield();
    }
    kputs("sched: round robin PASS (threads ");
    kput_dec(thread_a);
    kputs(" and ");
    kput_dec(thread_b);
    kputs(", counts ");
    kput_dec(g_kstate.counters[0]);
    kputs(" and ");
    kput_dec(g_kstate.counters[1]);
    kputs(")\n");
    kputs("timer: ");
    kput_dec(g_kstate.ticks);
    kputs(" ticks at 1 kHz\n");

    /* Processes (ADR 0005). The first writes through SYS_WRITE and exits. The second
     * writes to kernel text from ring 3 and must be killed by a page fault. */
    {
        size_t proc_a = user_spawn(user_prog_hello, user_prog_hello_len);
        size_t proc_b = user_spawn(user_prog_fault, user_prog_fault_len);

        for (spins = 0; sched_thread_state(proc_a) != SCHED_STATE_EXITED ||
                        sched_thread_state(proc_b) != SCHED_STATE_EXITED; spins++) {
            if (spins > 100000000ULL) {
                kpanic("user: processes did not finish");
            }
            sched_yield();
        }
        kputs("user: processes finished\n");
    }

    /* Services (ADR 0006): a client sends a message to a logger over IPC, and a flaky
     * service is restarted until its limit is reached. */
    service_start_all();
    for (spins = 0; service_status(SVC_FLAKY) != SVC_STATUS_FAILED ||
                    service_status(SVC_CLIENT) != SVC_STATUS_DONE; spins++) {
        if (spins > 100000000ULL) {
            kpanic("services did not settle");
        }
        sched_yield();
    }
    kputs("services: client delivered, flaky restart limit enforced\n");

    /* Tools (ADR 0010): install BRX1 images on the volume, then run them from disk. */
    tools_install();
    run_tool("echo", "hello from bright");
    run_tool("ls", NULL);
    run_tool("cat", "alpha");
    run_tool("cat", "missing");
    run_tool("nosuch", NULL);

    /* Security policy (ADR 0016): default deny, with the installer granted installs. */
    security_default_policy(&policy);
    pkg_set_policy(&policy, "installer");

    /* Packages (ADR 0011): publish the repository, reject a tampered package, install, run, remove. */
    if (repo_publish() != PKG_OK) {
        kpanic("repo: publish failed");
    }
    {
        struct sec_policy reader;

        sec_policy_init(&reader);
        (void)sec_policy_add(&reader, "reader", SEC_OP_FS_READ);
        pkg_set_policy(&reader, "reader");
        if (pkg_install("hello") != PKG_E_PERMISSION) {
            kpanic("security: install by an application without the grant was not refused");
        }
        pkg_set_policy(&policy, "installer");
    }
    /* Update trials (ADR 0017): stage a simulated release, trial it, roll it back. */
    if (sysrec.state == SYS_STATE_READY && install_update_trial_demo(&sysrec) != 0) {
        kpanic("installer: update trial demo failed");
    }
    if (pkg_selftest() != 0) {
        kpanic("pkg: tamper test failed");
    }
    if (pkg_install("hello") != PKG_OK) {
        kpanic("pkg: install failed");
    }
    run_tool("hello", NULL);
    run_tool("cat", "installed");
    run_tool("cat", "hello.txt");
    if (pkg_remove("hello") != PKG_OK) {
        kpanic("pkg: remove failed");
    }
    run_tool("hello", NULL);

    /* Desktop (ADR 0012, ADR 0013): scripted session on the framebuffer, if one was mapped. */
    if (fb_mapped) {
        struct gfx_surface surf;
        struct app_settings settings;
        struct app_facts facts;
        int rc;

        surf.pixels = (volatile uint32_t *)(uintptr_t)info->fb_base;
        surf.width = info->fb_width;
        surf.height = info->fb_height;
        surf.stride = info->fb_pitch / 4u;
        surf.format = info->fb_format;
        apps_load_settings(&settings);
        apps_collect_facts(&facts, &pmm);
        rc = desktop_session(&surf, &facts, &settings, &policy);
        if (rc < 0) {
            kpanic("desktop: session check failed");
        }
    }

    /* Shell (ADR 0018): interactive over the PS/2 keyboard until the user types exit. */
    shell_run(&policy, &pmm);

    /* Final test: a write to a thread's guard page must fault, and the handler halts. */
    sched_fault_guard(thread_a);
}
