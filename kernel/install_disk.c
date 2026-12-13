/*
 * Disk installer (ADR 0020).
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

int installdisk_list(void)
{
    struct gpt_part parts[MAX_PARTS];
    size_t n = 0;
    size_t k;
    uint64_t sectors = ahci_capacity();

    if (sectors == 0) {
        kputs("disks: no SATA disk\n");
        return -1;
    }
    kputs("disk ");
    kputs(ahci_model());
    kputs(", ");
    kput_dec(sectors);
    kputs(" sectors\n");
    if (gpt_scan(parts, MAX_PARTS, &n) != 0) {
        kputs("disks: no valid partition table\n");
        return -1;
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
    return 0;
}

static int name_is(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int write_one(uint64_t sectors, uint64_t lba, const uint8_t *buf)
{
    if (!disk_install_write_allowed(sectors, lba) || ahci_write(lba, buf) != 0) {
        kputs("install: write refused or failed at lba ");
        kput_dec(lba);
        kputs("\n");
        return -1;
    }
    return 0;
}

static int write_range(uint64_t sectors, uint64_t first, const uint8_t *buf, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++) {
        if (write_one(sectors, first + i, buf + (uint64_t)i * SECTOR_BYTES) != 0) return -1;
    }
    return 0;
}

int installdisk_run(const char *confirm)
{
    char phrase[DISK_PHRASE_MAX];
    struct gpt_spec specs[2];
    struct gpt_part parts[MAX_PARTS];
    uint8_t sector[SECTOR_BYTES];
    uint64_t sectors = ahci_capacity();
    uint64_t pa;
    uint8_t *buf;
    size_t n = 0;
    size_t i;
    int rc = -1;

    if (sectors == 0) {
        kputs("install: no SATA disk\n");
        return -1;
    }
    if (disk_install_phrase(ahci_model(), sectors, phrase, sizeof phrase) == 0) {
        kputs("install: disk description too long\n");
        return -1;
    }
    if (confirm == NULL || confirm[0] == '\0') {
        kputs("install: this erases every partition on disk ");
        kputs(ahci_model());
        kputs(" (");
        kput_dec(sectors);
        kputs(" sectors). To confirm, type: install ");
        kputs(phrase);
        kputs("\n");
        return 1;
    }
    if (!disk_confirm_matches(confirm, phrase)) {
        kputs("install: confirmation does not match, nothing was written\n");
        return 1;
    }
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

    (void)sec_audit_record("installer", "disk-write", "allow", ahci_model());

    /* Backup first, then primary, then the marker, and the protective MBR last. */
    if (write_range(sectors, sectors - 33u, buf + ENTRY_OFFSET, 32) != 0) goto out;
    if (write_one(sectors, sectors - 1u, buf + 2 * SECTOR_BYTES) != 0) goto out;
    if (write_range(sectors, 2, buf + ENTRY_OFFSET, 32) != 0) goto out;
    if (write_one(sectors, 1, buf + SECTOR_BYTES) != 0) goto out;
    if (write_one(sectors, DISK_VOL_FIRST, buf + MARKER_OFFSET) != 0) goto out;
    if (write_one(sectors, 0, buf) != 0) goto out;

    /* Verify by reading back: the table, the names, and the marker. */
    if (gpt_scan(parts, MAX_PARTS, &n) != 0 || n != 2) {
        kputs("install: read-back of the partition table failed\n");
        goto out;
    }
    if (parts[0].first != DISK_ESP_FIRST || parts[1].first != DISK_VOL_FIRST ||
        !name_is(parts[0].name, "BRIGHT-ESP") || !name_is(parts[1].name, "BRIGHT-VOL")) {
        kputs("install: read-back layout differs from the plan\n");
        goto out;
    }
    if (ahci_read(DISK_VOL_FIRST, sector) != 0) goto out;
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
