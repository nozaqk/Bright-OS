#include "virtio_blk.h"

#include "block.h"
#include "virtio.h"

#define BLK_T_IN   0u
#define BLK_T_OUT  1u
#define BLK_S_OK   0u

/* DMA page layout: request header, status byte, data sector. */
#define OFF_HDR    0u
#define OFF_STATUS 16u
#define OFF_DATA   512u
#define PAGE_BYTES 4096u

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int bound;
    struct virtq q;
    uint64_t dma_pa;
    uint64_t capacity;
} g_blk = { .magic = 0x424C4B0000000001ULL };

int virtio_blk_probe(const struct pci_dev *d)
{
    uint16_t io;
    uint16_t cfg;
    uint64_t lo;
    uint64_t hi;

    if (g_blk.bound) return -1;
    io = virtio_pci_enable(d);
    if (io == 0) return -1;

    virtio_device_begin(io);
    if (virtio_queue_setup(&g_blk.q, io, 0) != 0 ||
        virtio_dma_alloc(PAGE_BYTES, &g_blk.dma_pa) != 0) {
        virtio_device_fail(io);
        return -1;
    }

    /* Capacity is a 64-bit little-endian field at the start of device config. */
    cfg = virtio_config_offset(d);
    lo = virtio_config_read32(io, cfg, 0);
    hi = virtio_config_read32(io, cfg, 4);
    g_blk.capacity = lo | (hi << 32);
    if (g_blk.capacity == 0) {
        virtio_device_fail(io);
        return -1;
    }

    virtio_device_ready(io);
    g_blk.bound = 1;
    return 0;
}

uint64_t virtio_blk_capacity(void)
{
    return g_blk.bound ? g_blk.capacity : 0;
}

/* Runs one three-descriptor request: header, data, status. The data sector must already be in place for writes. */
static int blk_request(uint32_t type, uint64_t sector)
{
    volatile uint8_t *base = (volatile uint8_t *)(uintptr_t)g_blk.dma_pa;
    volatile uint32_t *h32 = (volatile uint32_t *)(uintptr_t)(g_blk.dma_pa + OFF_HDR);
    volatile uint64_t *h64 = (volatile uint64_t *)(uintptr_t)(g_blk.dma_pa + OFF_HDR + 8);
    volatile struct vring_desc *d0 = virtq_desc(&g_blk.q, 0);
    volatile struct vring_desc *d1 = virtq_desc(&g_blk.q, 1);
    volatile struct vring_desc *d2 = virtq_desc(&g_blk.q, 2);
    uint32_t len;

    h32[0] = type;
    h32[1] = 0;
    *h64 = sector;
    base[OFF_STATUS] = 0xFF;             /* device overwrites with its result */

    d0->addr = g_blk.dma_pa + OFF_HDR;
    d0->len = 16;
    d0->flags = VIRTQ_DESC_F_NEXT;
    d0->next = 1;

    d1->addr = g_blk.dma_pa + OFF_DATA;
    d1->len = BLOCK_SECTOR_SIZE;
    d1->flags = VIRTQ_DESC_F_NEXT | (type == BLK_T_IN ? VIRTQ_DESC_F_WRITE : 0);
    d1->next = 2;

    d2->addr = g_blk.dma_pa + OFF_STATUS;
    d2->len = 1;
    d2->flags = VIRTQ_DESC_F_WRITE;
    d2->next = 0;

    virtio_queue_submit(&g_blk.q, 0);
    if (virtio_queue_wait(&g_blk.q, &len) != 0) return -1;
    return base[OFF_STATUS] == BLK_S_OK ? 0 : -1;
}

int virtio_blk_read(uint64_t sector, uint8_t *buf)
{
    volatile uint8_t *data = (volatile uint8_t *)(uintptr_t)(g_blk.dma_pa + OFF_DATA);
    uint32_t i;

    if (!g_blk.bound) return -1;
    if (blk_request(BLK_T_IN, sector) != 0) return -1;
    for (i = 0; i < BLOCK_SECTOR_SIZE; i++) {
        buf[i] = data[i];
    }
    return 0;
}

int virtio_blk_write(uint64_t sector, const uint8_t *buf)
{
    volatile uint8_t *data = (volatile uint8_t *)(uintptr_t)(g_blk.dma_pa + OFF_DATA);
    uint32_t i;

    if (!g_blk.bound) return -1;
    for (i = 0; i < BLOCK_SECTOR_SIZE; i++) {
        data[i] = buf[i];
    }
    return blk_request(BLK_T_OUT, sector);
}
