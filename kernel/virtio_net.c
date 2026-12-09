#include "virtio_net.h"

#include "ioport.h"
#include "net_core.h"
#include "virtio.h"

#define NET_HDR_BYTES  10u           /* virtio_net_hdr without mergeable buffers */
#define NET_BUF_BYTES  2048u
#define NET_RX_BUFS    8u
#define NET_RXQ        0u
#define NET_TXQ        1u
#define VIRTIO_NET_F_MAC (1u << 5)

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int bound;
    uint16_t io;
    struct virtq rxq;
    struct virtq txq;
    uint64_t rx_pa;
    uint64_t tx_pa;
    uint8_t mac[6];
} g_net = { .magic = 0x4E45540000000001ULL };

int virtio_net_probe(const struct pci_dev *d)
{
    uint16_t io;
    uint16_t cfg;
    uint32_t i;
    int nonzero = 0;

    if (g_net.bound) return -1;
    io = virtio_pci_enable(d);
    if (io == 0) return -1;

    if (virtio_device_begin_features(io, VIRTIO_NET_F_MAC) != 0) {
        virtio_device_fail(io);
        return -1;
    }
    if (virtio_queue_setup(&g_net.rxq, io, NET_RXQ) != 0 ||
        virtio_queue_setup(&g_net.txq, io, NET_TXQ) != 0 ||
        g_net.rxq.size < NET_RX_BUFS ||
        virtio_dma_alloc((uint64_t)NET_RX_BUFS * NET_BUF_BYTES, &g_net.rx_pa) != 0 ||
        virtio_dma_alloc(NET_BUF_BYTES, &g_net.tx_pa) != 0) {
        virtio_device_fail(io);
        return -1;
    }

    /* The MAC address is the first six bytes of device config (valid because VIRTIO_NET_F_MAC was accepted). */
    cfg = virtio_config_offset(d);
    for (i = 0; i < 6; i++) {
        g_net.mac[i] = io_in8((uint16_t)(io + cfg + i));
        if (g_net.mac[i] != 0) nonzero = 1;
    }
    if (!nonzero) {
        virtio_device_fail(io);
        return -1;
    }

    /* Each receive descriptor names one fixed buffer; posting it means publishing its index. */
    for (i = 0; i < NET_RX_BUFS; i++) {
        volatile struct vring_desc *desc = virtq_desc(&g_net.rxq, i);

        desc->addr = g_net.rx_pa + (uint64_t)i * NET_BUF_BYTES;
        desc->len = NET_BUF_BYTES;
        desc->flags = VIRTQ_DESC_F_WRITE;
        desc->next = 0;
        virtio_queue_push(&g_net.rxq, (uint16_t)i);
    }
    virtio_device_ready(io);
    virtio_queue_kick(&g_net.rxq);

    g_net.io = io;
    g_net.bound = 1;
    return 0;
}

int virtio_net_mac(uint8_t mac[6])
{
    uint32_t i;

    if (!g_net.bound) return -1;
    for (i = 0; i < 6; i++) {
        mac[i] = g_net.mac[i];
    }
    return 0;
}

int virtio_net_send(const uint8_t *frame, size_t len)
{
    volatile uint8_t *buf = (volatile uint8_t *)(uintptr_t)g_net.tx_pa;
    volatile struct vring_desc *desc;
    uint32_t done;
    size_t i;

    if (!g_net.bound || frame == NULL || len == 0 || len > NET_MAX_FRAME) return -1;

    for (i = 0; i < NET_HDR_BYTES; i++) {
        buf[i] = 0;                    /* no offloads: the header is all zero */
    }
    for (i = 0; i < len; i++) {
        buf[NET_HDR_BYTES + i] = frame[i];
    }

    desc = virtq_desc(&g_net.txq, 0);
    desc->addr = g_net.tx_pa;
    desc->len = (uint32_t)(NET_HDR_BYTES + len);
    desc->flags = 0;                   /* device-readable */
    desc->next = 0;

    virtio_queue_submit(&g_net.txq, 0);
    return virtio_queue_wait(&g_net.txq, &done) == 0 ? 0 : -1;
}

int virtio_net_recv(uint8_t *out, size_t cap, size_t *frame_len)
{
    uint32_t id;
    uint32_t len;
    size_t n = 0;
    size_t i;

    if (!g_net.bound || out == NULL || frame_len == NULL) return -1;
    if (!virtio_queue_poll(&g_net.rxq, &id, &len)) return 0;

    /* Bounds: the buffer index must be one we posted, and the length must hold the header. */
    if (id < NET_RX_BUFS && len > NET_HDR_BYTES && len <= NET_BUF_BYTES) {
        size_t payload = len - NET_HDR_BYTES;
        volatile uint8_t *src = (volatile uint8_t *)(uintptr_t)
            (g_net.rx_pa + (uint64_t)id * NET_BUF_BYTES + NET_HDR_BYTES);

        if (payload <= cap) {
            for (i = 0; i < payload; i++) {
                out[i] = src[i];
            }
            n = payload;
        }
    }

    /* Repost the buffer whatever happened to the frame. */
    virtio_queue_push(&g_net.rxq, (uint16_t)id);
    virtio_queue_kick(&g_net.rxq);
    *frame_len = n;
    return 1;
}
