/*
 * AHCI (SATA) disk driver (ADR 0019, ADR 0021).
 */

#include "ahci.h"

#include "hal.h"
#include "pmm.h"

#define GHC_AE           0x80000000u
#define HBA_GHC          0x04u
#define HBA_PI           0x0Cu

#define PORT_BASE        0x100u
#define PORT_STRIDE      0x80u
#define PX_CLB           0x00u
#define PX_CLBU          0x04u
#define PX_FB            0x08u
#define PX_FBU           0x0Cu
#define PX_IS            0x10u
#define PX_CMD           0x18u
#define PX_TFD           0x20u
#define PX_SIG           0x24u
#define PX_SSTS          0x28u
#define PX_SERR          0x30u
#define PX_CI            0x38u

#define PX_CMD_ST        0x00000001u
#define PX_CMD_FRE       0x00000010u
#define PX_CMD_FR        0x00004000u
#define PX_CMD_CR        0x00008000u
#define PX_IS_TFES       0x40000000u
#define TFD_STS_BSY      0x80u
#define TFD_STS_DRQ      0x08u
#define TFD_STS_ERR      0x01u

#define SSTS_DET_PRESENT 3u
#define SSTS_IPM_ACTIVE  1u
#define SIG_SATA_DISK    0x00000101u

#define ATA_IDENTIFY      0xECu
#define ATA_READ_DMA_EXT  0x25u
#define ATA_WRITE_DMA_EXT 0x35u
#define ATA_FLUSH_EXT     0xEAu
#define FIS_H2D           0x27u
#define FIS_CMD_BIT       0x80u

#define CMD_HDR_CFL_DW    5u
#define CMD_HDR_WRITE     (1u << 6)
#define CT_PRDT_OFFSET    0x80u
#define CL_FIS_OFFSET     0x400u
#define PAGE_BYTES        4096u
#define SECTOR_BYTES      512u
#define SPIN_LIMIT        50000000u

struct ahci_disk {
    int bound;
    uint64_t abar;      /* register block of the controller this port belongs to */
    uint32_t pci_dev;   /* where that controller sits on bus 0 */
    uint32_t pci_fn;
    uint32_t port;
    uint64_t sectors;
    uint64_t cl_pa;
    uint64_t ct_pa;
    uint64_t data_pa;
    char model[41];
};

/* Non-zero magic keeps the whole state in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int count;
    struct ahci_disk d[AHCI_MAX_DISKS];
} g_ahci = { .magic = 0x4148434900000002ULL };

static int valid(int dk)
{
    return dk >= 0 && dk < AHCI_MAX_DISKS && g_ahci.d[dk].bound;
}

static volatile uint32_t *reg32(const struct ahci_disk *k, uint64_t off)
{
    return (volatile uint32_t *)(uintptr_t)(k->abar + off);
}

static uint32_t rd(const struct ahci_disk *k, uint64_t off)
{
    return *reg32(k, off);
}

static void wr(const struct ahci_disk *k, uint64_t off, uint32_t v)
{
    *reg32(k, off) = v;
}

static uint64_t port_reg(const struct ahci_disk *k, uint64_t reg)
{
    return PORT_BASE + (uint64_t)k->port * PORT_STRIDE + reg;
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

static int port_stop(const struct ahci_disk *k)
{
    uint64_t i;

    wr(k, port_reg(k, PX_CMD), rd(k, port_reg(k, PX_CMD)) & ~(PX_CMD_ST | PX_CMD_FRE));
    for (i = 0; i < SPIN_LIMIT; i++) {
        if ((rd(k, port_reg(k, PX_CMD)) & (PX_CMD_FR | PX_CMD_CR)) == 0) return 0;
    }
    return -1;
}

static int port_start(const struct ahci_disk *k)
{
    if (port_stop(k) != 0) return -1;
    wr(k, port_reg(k, PX_CLB), (uint32_t)k->cl_pa);
    wr(k, port_reg(k, PX_CLBU), (uint32_t)(k->cl_pa >> 32));
    wr(k, port_reg(k, PX_FB), (uint32_t)(k->cl_pa + CL_FIS_OFFSET));
    wr(k, port_reg(k, PX_FBU), (uint32_t)((k->cl_pa + CL_FIS_OFFSET) >> 32));
    wr(k, port_reg(k, PX_SERR), 0xFFFFFFFFu);
    wr(k, port_reg(k, PX_IS), 0xFFFFFFFFu);
    wr(k, port_reg(k, PX_CMD), rd(k, port_reg(k, PX_CMD)) | PX_CMD_FRE);
    wr(k, port_reg(k, PX_CMD), rd(k, port_reg(k, PX_CMD)) | PX_CMD_ST);
    return 0;
}

static int wait_not_busy(const struct ahci_disk *k)
{
    uint64_t i;

    for (i = 0; i < SPIN_LIMIT; i++) {
        if ((rd(k, port_reg(k, PX_TFD)) & (TFD_STS_BSY | TFD_STS_DRQ)) == 0) return 0;
    }
    return -1;
}

/*
 * Builds a register host-to-device FIS in command slot 0 and runs it. If bytes is non-zero, one
 * PRDT entry maps the disk's DMA data page; write selects the transfer direction.
 */
static int issue(const struct ahci_disk *k, uint8_t cmd, uint64_t lba, uint16_t count, int write,
                 uint32_t bytes)
{
    volatile uint8_t *ct = bytes_at(k->ct_pa);
    volatile uint8_t *ch = bytes_at(k->cl_pa);
    uint64_t i;

    for (i = 0; i < CT_PRDT_OFFSET; i++) ct[i] = 0;
    ct[0] = FIS_H2D;
    ct[1] = FIS_CMD_BIT;
    ct[2] = cmd;
    ct[4] = (uint8_t)lba;
    ct[5] = (uint8_t)(lba >> 8);
    ct[6] = (uint8_t)(lba >> 16);
    ct[7] = 0x40;
    ct[8] = (uint8_t)(lba >> 24);
    ct[9] = (uint8_t)(lba >> 32);
    ct[10] = (uint8_t)(lba >> 40);
    ct[12] = (uint8_t)count;
    ct[13] = (uint8_t)(count >> 8);

    if (bytes != 0) {
        put32(ct + CT_PRDT_OFFSET, (uint32_t)k->data_pa);
        put32(ct + CT_PRDT_OFFSET + 4, (uint32_t)(k->data_pa >> 32));
        put32(ct + CT_PRDT_OFFSET + 8, 0);
        put32(ct + CT_PRDT_OFFSET + 12, bytes - 1u);
    }
    put32(ch, CMD_HDR_CFL_DW | (write ? CMD_HDR_WRITE : 0u) | (bytes != 0 ? (1u << 16) : 0u));
    put32(ch + 4, 0);
    put32(ch + 8, (uint32_t)k->ct_pa);
    put32(ch + 12, (uint32_t)(k->ct_pa >> 32));

    if (wait_not_busy(k) != 0) return -1;
    wr(k, port_reg(k, PX_IS), 0xFFFFFFFFu);
    wr(k, port_reg(k, PX_CI), 1u);
    for (i = 0; ; i++) {
        if (i >= SPIN_LIMIT) return -1;
        if (rd(k, port_reg(k, PX_IS)) & PX_IS_TFES) return -1;
        if ((rd(k, port_reg(k, PX_CI)) & 1u) == 0) break;
    }
    return (rd(k, port_reg(k, PX_TFD)) & TFD_STS_ERR) ? -1 : 0;
}

static int identify(struct ahci_disk *k)
{
    volatile uint8_t *d = bytes_at(k->data_pa);
    uint64_t sec = 0;
    uint32_t n;
    uint32_t i;

    if (issue(k, ATA_IDENTIFY, 0, 0, 0, SECTOR_BYTES) != 0) return -1;
    for (i = 0; i < 8; i++) sec |= (uint64_t)d[200 + i] << (8u * i);
    if (sec == 0) {
        sec = (uint64_t)d[120] | ((uint64_t)d[121] << 8) | ((uint64_t)d[122] << 16) |
              ((uint64_t)d[123] << 24);
    }
    if (sec == 0) return -1;
    k->sectors = sec;

    for (i = 0; i < 40; i++) k->model[i] = (char)d[54u + (i ^ 1u)];
    n = 40;
    while (n > 0 && (k->model[n - 1] == ' ' || k->model[n - 1] == '\0')) n--;
    k->model[n] = '\0';
    return 0;
}

/* Brings up one implemented port as a disk. Returns 0 if a disk answered. */
static int bind_port(uint64_t abar, uint32_t port, uint32_t pci_dev, uint32_t pci_fn)
{
    struct ahci_disk *k;
    uint32_t ssts;
    uint32_t sig;
    int slot;

    slot = 0;
    while (slot < AHCI_MAX_DISKS && g_ahci.d[slot].bound) slot++;
    if (slot >= AHCI_MAX_DISKS) return -1;
    k = &g_ahci.d[slot];
    k->abar = abar;
    k->port = port;
    k->pci_dev = pci_dev;
    k->pci_fn = pci_fn;
    ssts = rd(k, port_reg(k, PX_SSTS));
    if ((ssts & 0xFu) != SSTS_DET_PRESENT || ((ssts >> 8) & 0xFu) != SSTS_IPM_ACTIVE) return -1;
    sig = rd(k, port_reg(k, PX_SIG));
    if (sig != SIG_SATA_DISK) return -1;

    if (dma_page(&k->cl_pa) != 0 || dma_page(&k->ct_pa) != 0 || dma_page(&k->data_pa) != 0) return -1;
    if (port_start(k) != 0) return -1;
    if (identify(k) != 0) return -1;
    k->bound = 1;
    g_ahci.count++;
    return 0;
}

int ahci_init(const struct pci_dev *dev)
{
    uint32_t cmd;
    uint32_t pi;
    uint32_t p;
    uint64_t abar;
    struct ahci_disk probe = { 0 };
    int added = 0;

    if (dev == NULL) return -1;
    abar = (uint64_t)(dev->bar[5] & 0xFFFFF000u);
    if (abar == 0) return -1;

    cmd = pci_read32(dev->bus, dev->dev, dev->fn, 0x04);
    pci_write32(dev->bus, dev->dev, dev->fn, 0x04, (cmd & 0xFFFFu) | 0x6u);

    probe.abar = abar;
    wr(&probe, HBA_GHC, rd(&probe, HBA_GHC) | GHC_AE);
    pi = rd(&probe, HBA_PI);
    for (p = 0; p < 32; p++) {
        if ((pi & (1u << p)) == 0) continue;
        if (g_ahci.count >= AHCI_MAX_DISKS) break;
        if (bind_port(abar, p, dev->dev, dev->fn) == 0) added++;
    }
    return added;
}

int ahci_location(int dk, uint32_t *pci_dev, uint32_t *pci_fn, uint32_t *port)
{
    if (!valid(dk)) return -1;
    *pci_dev = g_ahci.d[dk].pci_dev;
    *pci_fn = g_ahci.d[dk].pci_fn;
    *port = g_ahci.d[dk].port;
    return 0;
}

int ahci_disk_count(void)
{
    return g_ahci.count;
}

uint64_t ahci_capacity(int dk)
{
    return valid(dk) ? g_ahci.d[dk].sectors : 0;
}

const char *ahci_model(int dk)
{
    return valid(dk) ? g_ahci.d[dk].model : "";
}

int ahci_read(int dk, uint64_t lba, uint8_t *buf)
{
    struct ahci_disk *k;
    volatile uint8_t *d;
    uint32_t i;

    if (!valid(dk) || buf == NULL) return -1;
    k = &g_ahci.d[dk];
    if (lba >= k->sectors) return -1;
    d = bytes_at(k->data_pa);
    if (issue(k, ATA_READ_DMA_EXT, lba, 1, 0, SECTOR_BYTES) != 0) return -1;
    for (i = 0; i < SECTOR_BYTES; i++) buf[i] = d[i];
    return 0;
}

int ahci_write(int dk, uint64_t lba, const uint8_t *buf)
{
    struct ahci_disk *k;
    volatile uint8_t *d;
    uint32_t i;

    if (!valid(dk) || buf == NULL) return -1;
    k = &g_ahci.d[dk];
    if (lba >= k->sectors) return -1;
    d = bytes_at(k->data_pa);
    for (i = 0; i < SECTOR_BYTES; i++) d[i] = buf[i];
    if (issue(k, ATA_WRITE_DMA_EXT, lba, 1, 1, SECTOR_BYTES) != 0) return -1;
    return issue(k, ATA_FLUSH_EXT, 0, 0, 0, 0) == 0 ? 0 : -1;
}
