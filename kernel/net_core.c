#include "net_core.h"

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        dst[i] = src[i];
    }
}

static int bytes_equal(const uint8_t *a, const uint8_t *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

size_t net_build_arp_request(uint8_t *out, size_t cap, const uint8_t my_mac[6],
                             const uint8_t my_ip[4], const uint8_t target_ip[4])
{
    uint8_t *a = out + NET_ETH_HDR_LEN;
    size_t i;

    if (out == NULL || cap < NET_ARP_FRAME_LEN) return 0;

    for (i = 0; i < 6; i++) {
        out[i] = 0xFF;                 /* destination: broadcast */
    }
    copy_bytes(out + 6, my_mac, 6);
    out[12] = (uint8_t)(NET_ETHERTYPE_ARP >> 8);
    out[13] = (uint8_t)(NET_ETHERTYPE_ARP & 0xFF);

    a[0] = 0x00; a[1] = 0x01;          /* hardware type: Ethernet */
    a[2] = 0x08; a[3] = 0x00;          /* protocol type: IPv4 */
    a[4] = 6;                          /* hardware address length */
    a[5] = 4;                          /* protocol address length */
    a[6] = 0x00; a[7] = NET_ARP_OP_REQUEST;
    copy_bytes(a + 8, my_mac, 6);      /* sender hardware address */
    copy_bytes(a + 14, my_ip, 4);      /* sender protocol address */
    for (i = 0; i < 6; i++) {
        a[18 + i] = 0;                 /* target hardware address: unknown */
    }
    copy_bytes(a + 24, target_ip, 4);  /* target protocol address */
    return NET_ARP_FRAME_LEN;
}

int net_parse_arp(const uint8_t *frame, size_t len, struct net_arp *out)
{
    const uint8_t *a;
    uint16_t ethertype;
    uint16_t op;

    if (frame == NULL || out == NULL || len < NET_ETH_HDR_LEN + NET_ARP_LEN) return -1;
    ethertype = (uint16_t)((frame[12] << 8) | frame[13]);
    if (ethertype != NET_ETHERTYPE_ARP) return -1;

    a = frame + NET_ETH_HDR_LEN;
    if (a[0] != 0x00 || a[1] != 0x01) return -1;      /* Ethernet */
    if (a[2] != 0x08 || a[3] != 0x00) return -1;      /* IPv4 */
    if (a[4] != 6 || a[5] != 4) return -1;

    op = (uint16_t)((a[6] << 8) | a[7]);
    if (op != NET_ARP_OP_REQUEST && op != NET_ARP_OP_REPLY) return -1;

    out->op = op;
    copy_bytes(out->sender_mac, a + 8, 6);
    copy_bytes(out->sender_ip, a + 14, 4);
    copy_bytes(out->target_ip, a + 24, 4);
    return 0;
}

void arp_cache_init(struct arp_cache *c)
{
    unsigned i;

    for (i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        c->e[i].valid = 0;
    }
    c->next = 0;
}

void arp_cache_put(struct arp_cache *c, const uint8_t ip[4], const uint8_t mac[6])
{
    unsigned i;

    for (i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        if (c->e[i].valid && bytes_equal(c->e[i].ip, ip, 4)) {
            copy_bytes(c->e[i].mac, mac, 6);
            return;
        }
    }
    i = c->next;
    copy_bytes(c->e[i].ip, ip, 4);
    copy_bytes(c->e[i].mac, mac, 6);
    c->e[i].valid = 1;
    c->next = (c->next + 1) % NET_ARP_CACHE_SIZE;
}

int arp_cache_get(const struct arp_cache *c, const uint8_t ip[4], uint8_t mac[6])
{
    unsigned i;

    for (i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        if (c->e[i].valid && bytes_equal(c->e[i].ip, ip, 4)) {
            copy_bytes(mac, c->e[i].mac, 6);
            return 0;
        }
    }
    return -1;
}
