/*
 * Disk installer (ADR 0020, ADR 0021).
 */

#include "install_disk.h"

#include "ahci.h"
#include "disk_core.h"
#include "gpt.h"
#include "gpt_core.h"
#include "hal.h"
#include "kprint.h"
#include "pmm.h"
#include "security.h"

#define SECTOR_BYTES   512u
#define LAYOUT_PAGES   6u           /* table sectors, entry array, marker sector */
#define ENTRY_OFFSET   4096u        /* entry array starts at the second page */
#define MARKER_OFFSET  20480u       /* marker sector in the last page */
#define MARKER_TEXT    "BRIGHT-INSTALL\n"
#define MAX_PARTS      8u

static int name_is(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/*
 * 1 if disk dk starts with a FAT boot sector and no partition table: a FAT boot medium such as
 * the one this kernel boots from. The installer never erases such a disk (ADR 0021).
 */
static int holds_fat(int dk)
{
    uint8_t s[SECTOR_BYTES];

    if (ahci_read(dk, 0, s) != 0) return 0;
    if (s[510] != 0x55u || s[511] != 0xAAu) return 0;
    if (s[0x1C2] == 0xEEu) return 0;            /* protective MBR of a GPT disk */
    if (s[0x36] == 'F' && s[0x37] == 'A' && s[0x38] == 'T') return 1;
    if (s[0x52] == 'F' && s[0x53] == 'A' && s[0x54] == 'T') return 1;
    return 0;
}

/* Prints the partitions of disk dk, or a line saying there is no valid table. */
static void print_partitions(int dk)
{
    struct gpt_part parts[MAX_PARTS];
    size_t n = 0;
    size_t k;

    if (gpt_scan(dk, parts, MAX_PARTS, &n) != 0) {
        kputs("  no valid partition table\n");
        return;
    }
    for (k = 0; k < n; k++) {
        kputs("  ");
        kput_dec(k + 1);
        kputs(" ");
        kputs(parts[k].name);
        kputs(" ");
        kput_dec(parts[k].first);
        kputs("..");
        kput_dec(parts[k].last);
        kputs("\n");
    }
}

int installdisk_list(void)
{
    int count = ahci_disk_count();
    int dk;

    if (count == 0) {
        kputs("disks: no SATA disk\n");
        return -1;
    }
    for (dk = 0; dk < count; dk++) {
        kputs("disk ");
        kput_dec((uint64_t)dk);
        kputs(": ");
        kputs(ahci_model(dk));
        kputs(", ");
        kput_dec(ahci_capacity(dk));
        kputs(" sectors\n");
        if (holds_fat(dk)) {
            kputs("  holds a FAT volume: not erasable by this installer\n");
        } else {
            print_partitions(dk);
        }
    }
    return 0;
}

static int write_one(int dk, uint64_t sectors, uint64_t lba, const uint8_t *buf)
{
    if (!disk_install_write_allowed(sectors, lba) || ahci_write(dk, lba, buf) != 0) {
        kputs("install: write refused or failed at lba ");
        kput_dec(lba);
        kputs("\n");
        return -1;
    }
    return 0;
}

static int write_range(int dk, uint64_t sectors, uint64_t first, const uint8_t *buf, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++) {
        if (write_one(dk, sectors, first + i, buf + (uint64_t)i * SECTOR_BYTES) != 0) return -1;
    }
    return 0;
}

/* Erases disk dk and writes the layout. Called only after the phrase for dk matched. */
static int install_to(int dk)
{
    char detail[16];
    struct gpt_spec specs[2];
    struct gpt_part parts[MAX_PARTS];
    uint8_t sector[SECTOR_BYTES];
    uint64_t sectors = ahci_capacity(dk);
    uint64_t pa;
    uint8_t *buf;
    size_t n = 0;
    size_t i;
    int rc = -1;

    if (disk_plan(sectors, specs) != 0) {
        kputs("install: disk too small (need 8192 sectors)\n");
        return -1;
    }
    if (hal_pmm() == NULL || bright_pmm_alloc_contig(hal_pmm(), LAYOUT_PAGES, &pa) != BRIGHT_PMM_OK) {
        kputs("install: no memory for the layout\n");
        return -1;
    }
    buf = (uint8_t *)(uintptr_t)pa;
    for (i = 0; i < (size_t)LAYOUT_PAGES * 4096u; i++) buf[i] = 0;

    if (gpt_build(sectors, specs, 2, buf, buf + SECTOR_BYTES, buf + 2 * SECTOR_BYTES,
                  buf + ENTRY_OFFSET) != 0) {
        kputs("install: layout rejected\n");
        goto out;
    }
    for (i = 0; i < sizeof(MARKER_TEXT) - 1; i++) buf[MARKER_OFFSET + i] = (uint8_t)MARKER_TEXT[i];

    detail[0] = 'd';
    detail[1] = 'i';
    detail[2] = 's';
    detail[3] = 'k';
    detail[4] = (char)('0' + dk);
    detail[5] = '\0';
    (void)sec_audit_record("installer", "disk-write", "allow", detail);

    /* Backup first, then primary, then the marker, and the protective MBR last. */
    if (write_range(dk, sectors, sectors - 33u, buf + ENTRY_OFFSET, 32) != 0) goto out;
    if (write_one(dk, sectors, sectors - 1u, buf + 2 * SECTOR_BYTES) != 0) goto out;
    if (write_range(dk, sectors, 2, buf + ENTRY_OFFSET, 32) != 0) goto out;
    if (write_one(dk, sectors, 1, buf + SECTOR_BYTES) != 0) goto out;
    if (write_one(dk, sectors, DISK_VOL_FIRST, buf + MARKER_OFFSET) != 0) goto out;
    if (write_one(dk, sectors, 0, buf) != 0) goto out;

    /* Verify by reading back: the table, the names, and the marker. */
    if (gpt_scan(dk, parts, MAX_PARTS, &n) != 0 || n != 2) {
        kputs("install: read-back of the partition table failed\n");
        goto out;
    }
    if (parts[0].first != DISK_ESP_FIRST || parts[1].first != DISK_VOL_FIRST ||
        !name_is(parts[0].name, "BRIGHT-ESP") || !name_is(parts[1].name, "BRIGHT-VOL")) {
        kputs("install: read-back layout differs from the plan\n");
        goto out;
    }
    if (ahci_read(dk, DISK_VOL_FIRST, sector) != 0) goto out;
    for (i = 0; i < sizeof(MARKER_TEXT) - 1; i++) {
        if (sector[i] != (uint8_t)MARKER_TEXT[i]) {
            kputs("install: volume marker not found after write\n");
            goto out;
        }
    }
    kputs("install: partitions written and verified\n");
    rc = 0;

out:
    for (i = 0; i < LAYOUT_PAGES; i++) (void)bright_pmm_free_frame(hal_pmm(), pa + (uint64_t)i * 4096u);
    return rc;
}

/* Parses arg as a disk number. Returns 1 and sets *dk if arg is all digits, else 0. */
static int parse_number(const char *arg, int *dk)
{
    int v = 0;
    const char *p = arg;

    if (*p == '\0') return 0;
    for (; *p != '\0'; p++) {
        if (*p < '0' || *p > '9' || v > 100) return 0;
        v = v * 10 + (*p - '0');
    }
    *dk = v;
    return 1;
}

int installdisk_run(const char *arg)
{
    char phrase[DISK_PHRASE_MAX];
    int count = ahci_disk_count();
    int dk;

    if (count == 0) {
        kputs("install: no SATA disk\n");
        return -1;
    }
    if (arg == NULL || arg[0] == '\0') {
        kputs("install: choose a disk with: install N (see disks)\n");
        return 1;
    }
    if (parse_number(arg, &dk)) {
        if (dk >= count) {
            kputs("install: no disk ");
            kput_dec((uint64_t)dk);
            kputs("\n");
            return 1;
        }
        kputs("install: disk ");
        kput_dec((uint64_t)dk);
        kputs(" ");
        kputs(ahci_model(dk));
        kputs(", ");
        kput_dec(ahci_capacity(dk));
        kputs(" sectors. Erasing it removes:\n");
        if (holds_fat(dk)) {
            kputs("install: disk ");
            kput_dec((uint64_t)dk);
            kputs(" holds a FAT volume and cannot be erased by this installer\n");
            return 1;
        }
        print_partitions(dk);
        if (disk_install_phrase((unsigned)dk, ahci_model(dk), ahci_capacity(dk), phrase, sizeof phrase) == 0) {
            kputs("install: disk description too long\n");
            return 1;
        }
        kputs("install: to erase it, type: install ");
        kputs(phrase);
        kputs("\n");
        return 1;
    }
    for (dk = 0; dk < count; dk++) {
        if (disk_install_phrase((unsigned)dk, ahci_model(dk), ahci_capacity(dk), phrase, sizeof phrase) == 0) {
            continue;
        }
        if (disk_confirm_matches(arg, phrase)) {
            if (holds_fat(dk)) {
                kputs("install: disk ");
                kput_dec((uint64_t)dk);
                kputs(" holds a FAT volume and cannot be erased by this installer\n");
                return 1;
            }
            return install_to(dk);
        }
    }
    kputs("install: confirmation does not match, nothing was written\n");
    return 1;
}
