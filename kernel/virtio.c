#include "virtio.h"

#include "hal.h"
#include "ioport.h"
#include "pci_core.h"
#include "pmm.h"

#define SPIN_LIMIT         50000000u
#define PAGE               4096ULL
#define PCI_REG_COMMAND    0x04
#define PCI_CMD_IO         0x0001u
#define PCI_CMD_BUS_MASTER 0x0004u

uint16_t virtio_pci_enable(const struct pci_dev *d)
{
    uint32_t cmd;

    if (!pci_bar_is_io(d->bar[0])) return 0;
    /* The status half is written as zero, so no RW1C status bits are cleared by accident. */
    cmd = pci_read32(d->bus, d->dev, d->fn, PCI_REG_COMMAND);
    pci_write32(d->bus, d->dev, d->fn, PCI_REG_COMMAND,
                (cmd & 0xFFFFu) | PCI_CMD_IO | PCI_CMD_BUS_MASTER);
    return pci_bar_io_base(d->bar[0]);
}

static void reset_and_acknowledge(uint16_t io)
{
    io_out8(io + VIRTIO_REG_STATUS, 0);
    io_out8(io + VIRTIO_REG_STATUS, VIRTIO_STATUS_ACKNOWLEDGE);
    io_out8(io + VIRTIO_REG_STATUS, VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);
}

void virtio_device_begin(uint16_t io)
{
    reset_and_acknowledge(io);
    (void)io_in32(io + VIRTIO_REG_DEVICE_FEATURES);
    io_out32(io + VIRTIO_REG_GUEST_FEATURES, 0);
}

int virtio_device_begin_features(uint16_t io, uint32_t wanted)
{
    uint32_t offered;

    reset_and_acknowledge(io);
    offered = io_in32(io + VIRTIO_REG_DEVICE_FEATURES);
    if ((offered & wanted) != wanted) return -1;
    io_out32(io + VIRTIO_REG_GUEST_FEATURES, wanted);
    return 0;
}

void virtio_device_ready(uint16_t io)
{
    io_out8(io + VIRTIO_REG_STATUS,
            VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_DRIVER_OK);
}

void virtio_device_fail(uint16_t io)
{
    io_out8(io + VIRTIO_REG_STATUS, VIRTIO_STATUS_FAILED);
}

static void zero_bytes(uint64_t pa, uint64_t n)
{
    volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)pa;
    uint64_t i;

    for (i = 0; i < n; i++) {
        p[i] = 0;
    }
}

int virtio_dma_alloc(uint64_t bytes, uint64_t *pa)
{
    uint64_t pages = (bytes + PAGE - 1) / PAGE;

    if (hal_pmm() == NULL || pages == 0) return -1;
    if (bright_pmm_alloc_contig(hal_pmm(), pages, pa) != BRIGHT_PMM_OK) return -1;
    zero_bytes(*pa, pages * PAGE);
    return 0;
}

int virtio_queue_setup(struct virtq *q, uint16_t io, uint16_t index)
{
    io_out16(io + VIRTIO_REG_QUEUE_SELECT, index);
    q->size = io_in16(io + VIRTIO_REG_QUEUE_SIZE);
    if (virtio_vring_layout(q->size, &q->layout) != 0) return -1;
    if (virtio_dma_alloc(q->layout.total, &q->pa) != 0) return -1;

    /* The legacy transport takes the queue's base as a page frame number. */
    io_out32(io + VIRTIO_REG_QUEUE_PFN, (uint32_t)(q->pa / PAGE));
    q->io = io;
    q->index = index;
    q->avail_idx = 0;
    q->last_used = 0;
    return 0;
}

volatile struct vring_desc *virtq_desc(const struct virtq *q, uint32_t i)
{
    return (volatile struct vring_desc *)(uintptr_t)(q->pa + q->layout.desc_off + 16ULL * i);
}

void virtio_queue_push(struct virtq *q, uint16_t head)
{
    volatile uint16_t *avail = (volatile uint16_t *)(uintptr_t)(q->pa + q->layout.avail_off);
    uint16_t slot = (uint16_t)(q->avail_idx % q->size);

    avail[2 + slot] = head;          /* avail->ring[slot] */
    q->avail_idx++;
    __asm__ volatile("mfence" : : : "memory");
    avail[1] = q->avail_idx;         /* avail->idx */
    __asm__ volatile("mfence" : : : "memory");
}

void virtio_queue_kick(struct virtq *q)
{
    io_out16(q->io + VIRTIO_REG_QUEUE_NOTIFY, q->index);
}

void virtio_queue_submit(struct virtq *q, uint16_t head)
{
    virtio_queue_push(q, head);
    virtio_queue_kick(q);
}

int virtio_queue_poll(struct virtq *q, uint32_t *id, uint32_t *len)
{
    volatile uint16_t *used_idx = (volatile uint16_t *)(uintptr_t)(q->pa + q->layout.used_off + 2);
    volatile uint32_t *used_elem = (volatile uint32_t *)(uintptr_t)(q->pa + q->layout.used_off + 4);
    uint32_t k;

    if (*used_idx == q->last_used) return 0;
    __asm__ volatile("mfence" : : : "memory");
    k = (uint32_t)(q->last_used % q->size);
    q->last_used++;
    *id = used_elem[2 * k];          /* element is {id, len} */
    *len = used_elem[2 * k + 1];
    return 1;
}

int virtio_queue_wait(struct virtq *q, uint32_t *len)
{
    uint32_t spins;
    uint32_t id;

    for (spins = 0; !virtio_queue_poll(q, &id, len); spins++) {
        if (spins > SPIN_LIMIT) return -1;
    }
    return 0;
}

uint32_t virtio_config_read32(uint16_t io, uint16_t cfg_off, uint32_t field_off)
{
    return io_in32((uint16_t)(io + cfg_off + field_off));
}

uint16_t virtio_config_offset(const struct pci_dev *d)
{
    return pci_msix_enabled(d->bus, d->dev, d->fn) ? 0x18 : VIRTIO_REG_CONFIG;
}
