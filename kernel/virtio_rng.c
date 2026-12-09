#include "virtio_rng.h"

#include "hal.h"
#include "ioport.h"
#include "kprint.h"
#include "pci.h"
#include "pci_core.h"
#include "pmm.h"
#include "virtio_core.h"

/* Legacy virtio-pci register block, offsets from the I/O BAR. */
#define REG_DEVICE_FEATURES 0x00
#define REG_GUEST_FEATURES  0x04
#define REG_QUEUE_PFN       0x08
#define REG_QUEUE_SIZE      0x0C
#define REG_QUEUE_SELECT    0x0E
#define REG_QUEUE_NOTIFY    0x10
#define REG_STATUS          0x12

#define STATUS_ACKNOWLEDGE  0x01
#define STATUS_DRIVER       0x02
#define STATUS_DRIVER_OK    0x04
#define STATUS_FAILED       0x80

#define DESC_F_WRITE        0x0002
#define PCI_REG_COMMAND     0x04
#define PCI_CMD_IO          0x0001
#define PCI_CMD_BUS_MASTER  0x0004
#define PCI_PAGE            4096ULL
#define RNG_MAX             256u
#define SPIN_LIMIT          50000000u

struct vring_desc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} __attribute__((packed));

_Static_assert(sizeof(struct vring_desc) == 16, "virtq descriptor is 16 bytes");

struct rng_state {
    uint64_t magic;        /* non-zero: keeps this object in .data */
    int bound;
    uint16_t io;
    uint32_t qsize;
    struct vring_layout layout;
    uint64_t ring_pa;
    uint64_t buf_pa;
    uint16_t avail_idx;
    uint16_t last_used;
};

static struct rng_state g_rng = { .magic = 0x5652494E47000001ULL };

static void fail_device(uint16_t io)
{
    io_out8(io + REG_STATUS, STATUS_FAILED);
}

static void zero_bytes(uint64_t pa, uint64_t n)
{
    volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)pa;
    uint64_t i;

    for (i = 0; i < n; i++) {
        p[i] = 0;
    }
}

int virtio_rng_probe(const struct pci_dev *d)
{
    uint32_t cmd;
    uint16_t io;
    uint64_t pages;
    BrightPmm *pmm = hal_pmm();

    if (g_rng.bound) return -1;
    if (pmm == NULL || !pci_bar_is_io(d->bar[0])) return -1;

    io = pci_bar_io_base(d->bar[0]);
    /* Enable I/O decoding and bus mastering. The status half is written as zero, so no status bits clear. */
    cmd = pci_read32(d->bus, d->dev, d->fn, PCI_REG_COMMAND);
    pci_write32(d->bus, d->dev, d->fn, PCI_REG_COMMAND,
                (cmd & 0xFFFFu) | PCI_CMD_IO | PCI_CMD_BUS_MASTER);

    /* Reset, then acknowledge and claim the device. No optional features are accepted. */
    io_out8(io + REG_STATUS, 0);
    io_out8(io + REG_STATUS, STATUS_ACKNOWLEDGE);
    io_out8(io + REG_STATUS, STATUS_ACKNOWLEDGE | STATUS_DRIVER);
    (void)io_in32(io + REG_DEVICE_FEATURES);
    io_out32(io + REG_GUEST_FEATURES, 0);

    io_out16(io + REG_QUEUE_SELECT, 0);
    g_rng.qsize = io_in16(io + REG_QUEUE_SIZE);
    if (virtio_vring_layout(g_rng.qsize, &g_rng.layout) != 0) {
        fail_device(io);
        return -1;
    }

    pages = (g_rng.layout.total + PCI_PAGE - 1) / PCI_PAGE;
    if (bright_pmm_alloc_contig(pmm, pages, &g_rng.ring_pa) != BRIGHT_PMM_OK ||
        bright_pmm_alloc_frame(pmm, &g_rng.buf_pa) != BRIGHT_PMM_OK) {
        fail_device(io);
        return -1;
    }
    zero_bytes(g_rng.ring_pa, pages * PCI_PAGE);
    zero_bytes(g_rng.buf_pa, PCI_PAGE);

    /* The legacy transport takes the queue's base as a page frame number. */
    io_out32(io + REG_QUEUE_PFN, (uint32_t)(g_rng.ring_pa / PCI_PAGE));
    io_out8(io + REG_STATUS, STATUS_ACKNOWLEDGE | STATUS_DRIVER | STATUS_DRIVER_OK);

    g_rng.io = io;
    g_rng.avail_idx = 0;
    g_rng.last_used = 0;
    g_rng.bound = 1;
    return 0;
}

int virtio_rng_read(uint8_t *buf, uint32_t len)
{
    volatile struct vring_desc *desc;
    volatile uint16_t *avail;
    volatile uint16_t *used_idx;
    volatile uint32_t *used_elem;
    uint32_t spins;
    uint32_t got;
    uint16_t slot;
    uint32_t i;

    if (!g_rng.bound || len == 0 || len > RNG_MAX) return -1;

    desc = (volatile struct vring_desc *)(uintptr_t)(g_rng.ring_pa + g_rng.layout.desc_off);
    avail = (volatile uint16_t *)(uintptr_t)(g_rng.ring_pa + g_rng.layout.avail_off);
    used_idx = (volatile uint16_t *)(uintptr_t)(g_rng.ring_pa + g_rng.layout.used_off + 2);
    used_elem = (volatile uint32_t *)(uintptr_t)(g_rng.ring_pa + g_rng.layout.used_off + 4);

    /* One device-writable descriptor pointing at the DMA buffer. */
    desc[0].addr = g_rng.buf_pa;
    desc[0].len = len;
    desc[0].flags = DESC_F_WRITE;
    desc[0].next = 0;

    slot = (uint16_t)(g_rng.avail_idx % g_rng.qsize);
    avail[2 + slot] = 0;               /* ring[slot] = descriptor 0 */
    g_rng.avail_idx++;
    __asm__ volatile("mfence" : : : "memory");
    avail[1] = g_rng.avail_idx;        /* avail->idx */
    __asm__ volatile("mfence" : : : "memory");

    io_out16(g_rng.io + REG_QUEUE_NOTIFY, 0);

    for (spins = 0; *used_idx == g_rng.last_used; spins++) {
        if (spins > SPIN_LIMIT) return -1;
    }
    g_rng.last_used++;
    got = used_elem[2 * ((g_rng.last_used - 1) % g_rng.qsize) + 1]; /* element is {id, len} */
    if (got > len) got = len;

    for (i = 0; i < got; i++) {
        buf[i] = *(volatile uint8_t *)(uintptr_t)(g_rng.buf_pa + i);
    }
    return (int)got;
}

int virtio_rng_selftest(void)
{
    uint8_t a[32];
    uint8_t b[32];
    int na;
    int nb;
    int nonzero_a = 0;
    int nonzero_b = 0;
    int differ = 0;
    uint32_t i;

    na = virtio_rng_read(a, sizeof(a));
    nb = virtio_rng_read(b, sizeof(b));
    if (na != (int)sizeof(a) || nb != (int)sizeof(b)) {
        kputs("virtio-rng: short read\n");
        return -1;
    }
    for (i = 0; i < sizeof(a); i++) {
        if (a[i] != 0) nonzero_a = 1;
        if (b[i] != 0) nonzero_b = 1;
        if (a[i] != b[i]) differ = 1;
    }
    if (!nonzero_a || !nonzero_b || !differ) {
        kputs("virtio-rng: FAIL (zero or repeated output)\n");
        return -1;
    }
    kputs("virtio-rng: PASS (32 bytes, two reads differ)\n");
    return 0;
}
