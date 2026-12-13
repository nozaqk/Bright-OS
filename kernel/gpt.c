/*
 * GPT reading, the write gate, and the disk self-test (ADR 0019).
 */

#include "gpt.h"

#include "ahci.h"
#include "hal.h"
#include "kprint.h"
#include "pmm.h"

#define ENTRY_PAGES 4u                 /* 128 entries * 128 bytes = 16 KiB */
#define MARKER      "BRIGHT-SATA-TEST"
#define MAX_PARTS   8u

int gpt_scan(struct gpt_part *parts, size_t cap, size_t *count)
{
    uint8_t sec[GPT_SECTOR];
    uint8_t *ents;
    struct gpt_header h;
    struct gpt_part p;
    uint64_t sectors = ahci_capacity();
    uint64_t total;
    uint64_t s;
    uint64_t pa;
    uint64_t nsec;
    size_t k;
    size_t n = 0;
    uint32_t i;
    int rc = -1;

    *count = 0;
    if (sectors == 0 || ahci_read(1, sec) != 0) return -1;
    if (gpt_header_parse(sec, &h) != 0 || h.my_lba != 1 || h.alt_lba != sectors - 1) return -1;

    total = (uint64_t)h.entries_count * h.entry_size;
    if (total > (uint64_t)ENTRY_PAGES * 4096u || h.entries_lba + (total + GPT_SECTOR - 1) / GPT_SECTOR > h.first_usable) {
        return -1;
    }
    if (bright_pmm_alloc_contig(hal_pmm(), ENTRY_PAGES, &pa) != BRIGHT_PMM_OK) return -1;
    ents = (uint8_t *)(uintptr_t)pa;

    nsec = (total + GPT_SECTOR - 1) / GPT_SECTOR;
    for (s = 0; s < nsec; s++) {
        uint64_t off = s * GPT_SECTOR;
        uint64_t len = total - off < GPT_SECTOR ? total - off : GPT_SECTOR;

        if (ahci_read(h.entries_lba + s, sec) != 0) goto done;
        for (i = 0; i < len; i++) ents[off + i] = sec[i];
    }
    if (gpt_entries_verify(&h, ents, (size_t)total) != 0) goto done;

    for (k = 0; k < h.entries_count; k++) {
        if (gpt_entry_parse(ents + k * h.entry_size, h.entry_size, &p) && n < cap) {
            parts[n++] = p;
        }
    }
    *count = n;
    rc = 0;

done:
    for (i = 0; i < ENTRY_PAGES; i++) (void)bright_pmm_free_frame(hal_pmm(), pa + (uint64_t)i * 4096u);
    return rc;
}

int gpt_safe_write(const struct gpt_part *parts, size_t n, uint64_t lba, const uint8_t *buf)
{
    if (!gpt_write_allowed(parts, n, lba, 1)) return -1;
    return ahci_write(lba, buf);
}

int disk_selftest(void)
{
    struct gpt_part parts[MAX_PARTS];
    uint8_t sec[GPT_SECTOR];
    uint8_t back[GPT_SECTOR];
    uint8_t zero[GPT_SECTOR];
    size_t n = 0;
    size_t k;
    size_t found = (size_t)-1;
    uint64_t lba;
    uint32_t i;
    static const char marker[] = MARKER;

    if (gpt_scan(parts, MAX_PARTS, &n) != 0) {
        kputs("sata: GPT not valid\n");
        return -1;
    }
    for (k = 0; k < n; k++) {
        if (gpt_write_allowed(parts, n, parts[k].first, 1) && found == (size_t)-1) found = k;
    }
    if (found == (size_t)-1) {
        kputs("sata: no BRIGHT-TEST partition, writes stay disabled\n");
        return -1;
    }
    kputs("gpt: partition BRIGHT-TEST lba ");
    kput_dec(parts[found].first);
    kputs("..");
    kput_dec(parts[found].last);
    kputs("\n");

    if (ahci_read(parts[found].first, sec) != 0) return -1;
    for (i = 0; marker[i] != '\0'; i++) {
        if (sec[i] != (uint8_t)marker[i]) {
            kputs("sata: test partition marker missing\n");
            return -1;
        }
    }
    kputs("sata: test partition marker ok\n");

    /* The write gate refuses the partition table, even though the disk is writable. */
    for (i = 0; i < GPT_SECTOR; i++) zero[i] = 0;
    if (gpt_safe_write(parts, n, 0, zero) == 0) {
        kputs("sata: write to LBA 0 was not refused\n");
        return -1;
    }
    kputs("sata: write to LBA 0 refused (outside BRIGHT-TEST)\n");

    /* Round trip inside BRIGHT-TEST, on the sector after the marker. */
    lba = parts[found].first + 1;
    for (i = 0; i < GPT_SECTOR; i++) sec[i] = (uint8_t)(i * 7u + 3u);
    if (gpt_safe_write(parts, n, lba, sec) != 0 || ahci_read(lba, back) != 0) {
        kputs("sata: write test failed\n");
        return -1;
    }
    for (i = 0; i < GPT_SECTOR; i++) {
        if (back[i] != sec[i]) {
            kputs("sata: write test mismatch\n");
            return -1;
        }
    }
    kputs("sata: write test PASS at lba ");
    kput_dec(lba);
    kputs("\n");
    return 0;
}
