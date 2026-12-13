/*
 * AHCI (SATA) disk driver (ADR 0019).
 */

#include "ahci.h"

#include "hal.h"
#include "pmm.h"

#define GHC_AE          0x80000000u
#define HBA_GHC         0x04u
#define HBA_PI          0x0Cu

#define PORT_BASE       0x100u
#define PORT_STRIDE     0x80u
#define PX_CLB          0x00u
#define PX_CLBU         0x04u
#define PX_FB           0x08u
#define PX_FBU          0x0Cu
#define PX_IS           0x10u
#define PX_CMD          0x18u
#define PX_TFD          0x20u
#define PX_SIG          0x24u
#define PX_SSTS         0x28u
#define PX_SERR         0x30u
#define PX_CI           0x38u

#define PX_CMD_ST       0x00000001u
#define PX_CMD_FRE      0x00000010u
#define PX_CMD_FR       0x00004000u
#define PX_CMD_CR       0x00008000u
#define PX_IS_TFES      0x40000000u
#define TFD_STS_BSY     0x80u
#define TFD_STS_DRQ     0x08u
#define TFD_STS_ERR     0x01u

#define SSTS_DET_PRESENT 3u
#define SSTS_IPM_ACTIVE  1u
#define SIG_SATA_DISK    0x00000101u

#define ATA_IDENTIFY     0xECu
#define ATA_READ_DMA_EXT 0x25u
#define ATA_WRITE_DMA_EXT 0x35u
#define ATA_FLUSH_EXT    0xEAu
#define FIS_H2D          0x27u
#define FIS_CMD_BIT      0x80u

#define CMD_HDR_CFL_DW   5u        /* command FIS length in dwords */
#define CMD_HDR_WRITE    (1u << 6)
#define CT_PRDT_OFFSET   0x80u     /* physical region descriptor table in the command table */
#define CL_FIS_OFFSET    0x400u    /* received FIS area, after the 1 KiB command list */
#define PAGE_BYTES       4096u
#define SECTOR_BYTES     512u
#define SPIN_LIMIT       50000000u

/* Non-zero magic keeps the whole state in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int bound;
    uint64_t abar;
    uint32_t port;
    uint64_t sectors;
    uint64_t cl_pa;     /* command list and received FIS */
    uint64_t ct_pa;     /* command table */
    uint64_t data_pa;   /* one sector of DMA data */
    char model[41];
} g_ahci = { .magic = 0x4148434900000001ULL };

static volatile uint32_t *reg32(uint64_t off)
{
    return (volatile uint32_t *)(uintptr_t)(g_ahci.abar + off);
}

static uint32_t rd(uint64_t off)
{
    return *reg32(off);
}

static void wr(uint64_t off, uint32_t v)
{
    *reg32(off) = v;
}

static uint64_t port_reg(uint64_t reg)
{
    return PORT_BASE + (uint64_t)g_ahci.port * PORT_STRIDE + reg;
}

static volatile uint8_t *bytes_at(uint64_t pa)
{
    return (volatile uint8_t *)(uintptr_t)pa;
}

static void put32(volatile uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int dma_page(uint64_t *pa)
{
    uint64_t i;
    volatile uint8_t *p;

    if (hal_pmm() == NULL) return -1;
    if (bright_pmm_alloc_contig(hal_pmm(), 1, pa) != BRIGHT_PMM_OK) return -1;
    p = bytes_at(*pa);
    for (i = 0; i < PAGE_BYTES; i++) p[i] = 0;
    return 0;
}

static int port_stop(void)
{
    uint64_t i;

    wr(port_reg(PX_CMD), rd(port_reg(PX_CMD)) & ~(PX_CMD_ST | PX_CMD_FRE));
    for (i = 0; i < SPIN_LIMIT; i++) {
        if ((rd(port_reg(PX_CMD)) & (PX_CMD_FR | PX_CMD_CR)) == 0) return 0;
    }
    return -1;
}

static int port_start(void)
{
    if (port_stop() != 0) return -1;
    wr(port_reg(PX_CLB), (uint32_t)g_ahci.cl_pa);
    wr(port_reg(PX_CLBU), (uint32_t)(g_ahci.cl_pa >> 32));
    wr(port_reg(PX_FB), (uint32_t)(g_ahci.cl_pa + CL_FIS_OFFSET));
    wr(port_reg(PX_FBU), (uint32_t)((g_ahci.cl_pa + CL_FIS_OFFSET) >> 32));
    wr(port_reg(PX_SERR), 0xFFFFFFFFu);
    wr(port_reg(PX_IS), 0xFFFFFFFFu);
    wr(port_reg(PX_CMD), rd(port_reg(PX_CMD)) | PX_CMD_FRE);
    wr(port_reg(PX_CMD), rd(port_reg(PX_CMD)) | PX_CMD_ST);
    return 0;
}

static int wait_not_busy(void)
{
    uint64_t i;

    for (i = 0; i < SPIN_LIMIT; i++) {
        if ((rd(port_reg(PX_TFD)) & (TFD_STS_BSY | TFD_STS_DRQ)) == 0) return 0;
    }
    return -1;
}

/*
 * Builds a register host-to-device FIS in command slot 0 and runs it. If bytes is non-zero, one
 * PRDT entry maps the DMA data page; write selects the transfer direction.
 */
static int issue(uint8_t cmd, uint64_t lba, uint16_t count, int write, uint32_t bytes)
{
    volatile uint8_t *ct = bytes_at(g_ahci.ct_pa);
    volatile uint8_t *ch = bytes_at(g_ahci.cl_pa);
    uint64_t i;

    for (i = 0; i < CT_PRDT_OFFSET; i++) ct[i] = 0;
    ct[0] = FIS_H2D;
    ct[1] = FIS_CMD_BIT;
    ct[2] = cmd;
    ct[4] = (uint8_t)lba;
    ct[5] = (uint8_t)(lba >> 8);
    ct[6] = (uint8_t)(lba >> 16);
    ct[7] = 0x40;                       /* LBA mode */
    ct[8] = (uint8_t)(lba >> 24);
    ct[9] = (uint8_t)(lba >> 32);
    ct[10] = (uint8_t)(lba >> 40);
    ct[12] = (uint8_t)count;
    ct[13] = (uint8_t)(count >> 8);

    if (bytes != 0) {
        put32(ct + CT_PRDT_OFFSET, (uint32_t)g_ahci.data_pa);
        put32(ct + CT_PRDT_OFFSET + 4, (uint32_t)(g_ahci.data_pa >> 32));
        put32(ct + CT_PRDT_OFFSET + 8, 0);
        put32(ct + CT_PRDT_OFFSET + 12, bytes - 1u);
    }
    put32(ch, CMD_HDR_CFL_DW | (write ? CMD_HDR_WRITE : 0u) | (bytes != 0 ? (1u << 16) : 0u));
    put32(ch + 4, 0);
    put32(ch + 8, (uint32_t)g_ahci.ct_pa);
    put32(ch + 12, (uint32_t)(g_ahci.ct_pa >> 32));

    if (wait_not_busy() != 0) return -1;
    wr(port_reg(PX_IS), 0xFFFFFFFFu);
    wr(port_reg(PX_CI), 1u);
    for (i = 0; ; i++) {
        if (i >= SPIN_LIMIT) return -1;
        if (rd(port_reg(PX_IS)) & PX_IS_TFES) return -1;
        if ((rd(port_reg(PX_CI)) & 1u) == 0) break;
    }
    return (rd(port_reg(PX_TFD)) & TFD_STS_ERR) ? -1 : 0;
}

static int identify(void)
{
    volatile uint8_t *d = bytes_at(g_ahci.data_pa);
    uint64_t sec = 0;
    uint32_t n;
    uint32_t i;

    if (issue(ATA_IDENTIFY, 0, 0, 0, SECTOR_BYTES) != 0) return -1;
    /* Words 100-103: LBA48 sector count. Words 60-61: LBA28 count, used if the first is zero. */
    for (i = 0; i < 8; i++) sec |= (uint64_t)d[200 + i] << (8u * i);
    if (sec == 0) {
        sec = (uint64_t)d[120] | ((uint64_t)d[121] << 8) | ((uint64_t)d[122] << 16) |
              ((uint64_t)d[123] << 24);
    }
    if (sec == 0) return -1;
    g_ahci.sectors = sec;

    /* Words 27-46: model string, two characters per word, high byte first. */
    for (i = 0; i < 40; i++) g_ahci.model[i] = (char)d[54u + (i ^ 1u)];
    n = 40;
    while (n > 0 && (g_ahci.model[n - 1] == ' ' || g_ahci.model[n - 1] == '\0')) n--;
    g_ahci.model[n] = '\0';
    return 0;
}

int ahci_init(const struct pci_dev *d)
{
    uint32_t cmd;
    uint32_t pi;
    uint32_t p;

    if (g_ahci.bound || d == NULL) return -1;
    g_ahci.abar = (uint64_t)(d->bar[5] & 0xFFFFF000u);
    if (g_ahci.abar == 0) return -1;

    /* Memory space and bus mastering on; the status bits are write-one-to-clear, so they stay 0. */
    cmd = pci_read32(d->bus, d->dev, d->fn, 0x04);
    pci_write32(d->bus, d->dev, d->fn, 0x04, (cmd & 0xFFFFu) | 0x6u);

    wr(HBA_GHC, rd(HBA_GHC) | GHC_AE);
    pi = rd(HBA_PI);
    for (p = 0; p < 32; p++) {
        uint32_t ssts;

        if ((pi & (1u << p)) == 0) continue;
        g_ahci.port = p;
        ssts = rd(port_reg(PX_SSTS));
        if ((ssts & 0xFu) != SSTS_DET_PRESENT || ((ssts >> 8) & 0xFu) != SSTS_IPM_ACTIVE) continue;
        if (rd(port_reg(PX_SIG)) != SIG_SATA_DISK) continue;

        if (dma_page(&g_ahci.cl_pa) != 0 || dma_page(&g_ahci.ct_pa) != 0 ||
            dma_page(&g_ahci.data_pa) != 0) {
            return -1;
        }
        if (port_start() != 0) return -1;
        if (identify() != 0) return -1;
        g_ahci.bound = 1;
        return 0;
    }
    return -1;
}

uint64_t ahci_capacity(void)
{
    return g_ahci.bound ? g_ahci.sectors : 0;
}

const char *ahci_model(void)
{
    return g_ahci.model;
}

int ahci_read(uint64_t lba, uint8_t *buf)
{
    volatile uint8_t *d = bytes_at(g_ahci.data_pa);
    uint32_t i;

    if (!g_ahci.bound || buf == NULL || lba >= g_ahci.sectors) return -1;
    if (issue(ATA_READ_DMA_EXT, lba, 1, 0, SECTOR_BYTES) != 0) return -1;
    for (i = 0; i < SECTOR_BYTES; i++) buf[i] = d[i];
    return 0;
}

int ahci_write(uint64_t lba, const uint8_t *buf)
{
    volatile uint8_t *d = bytes_at(g_ahci.data_pa);
    uint32_t i;

    if (!g_ahci.bound || buf == NULL || lba >= g_ahci.sectors) return -1;
    for (i = 0; i < SECTOR_BYTES; i++) d[i] = buf[i];
    if (issue(ATA_WRITE_DMA_EXT, lba, 1, 1, SECTOR_BYTES) != 0) return -1;
    return issue(ATA_FLUSH_EXT, 0, 0, 0, 0) == 0 ? 0 : -1;
}
