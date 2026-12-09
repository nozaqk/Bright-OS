#include "virtio_rng.h"

#include "hal.h"
#include "kprint.h"
#include "pci.h"
#include "pmm.h"
#include "virtio.h"

#define RNG_MAX    256u
#define PAGE_BYTES 4096u

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int bound;
    struct virtq q;
    uint64_t buf_pa;
} g_rng = { .magic = 0x5652494E47000001ULL };

int virtio_rng_probe(const struct pci_dev *d)
{
    uint16_t io;

    if (g_rng.bound) return -1;
    io = virtio_pci_enable(d);
    if (io == 0) return -1;

    virtio_device_begin(io);
    if (virtio_queue_setup(&g_rng.q, io, 0) != 0 ||
        virtio_dma_alloc(PAGE_BYTES, &g_rng.buf_pa) != 0) {
        virtio_device_fail(io);
        return -1;
    }
    virtio_device_ready(io);
    g_rng.bound = 1;
    return 0;
}

int virtio_rng_read(uint8_t *buf, uint32_t len)
{
    volatile struct vring_desc *desc;
    uint32_t got;
    uint32_t i;

    if (!g_rng.bound || len == 0 || len > RNG_MAX) return -1;

    /* One device-writable descriptor pointing at the DMA buffer. */
    desc = virtq_desc(&g_rng.q, 0);
    desc->addr = g_rng.buf_pa;
    desc->len = len;
    desc->flags = VIRTQ_DESC_F_WRITE;
    desc->next = 0;

    virtio_queue_submit(&g_rng.q, 0);
    if (virtio_queue_wait(&g_rng.q, &got) != 0) return -1;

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
