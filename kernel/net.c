#include "net.h"

#include "kprint.h"
#include "net_core.h"
#include "virtio_net.h"

#define RESOLVE_ATTEMPTS 5u
#define RESOLVE_SPINS    2000000u

/* Non-zero magic keeps this object in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    int ready;
    uint8_t mac[6];
    uint8_t ip[4];                   /* static: QEMU user-mode guest address */
    struct arp_cache cache;
} g_nw = { .magic = 0x4E45540000000002ULL, .ip = { 10, 0, 2, 15 } };

static int ip_equal(const uint8_t a[4], const uint8_t b[4])
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

static int net_send(const uint8_t *frame, size_t len)
{
    return virtio_net_send(frame, len);
}

int net_init(void)
{
    arp_cache_init(&g_nw.cache);
    if (virtio_net_mac(g_nw.mac) != 0) return -1;
    g_nw.ready = 1;
    return 0;
}

void net_mac(uint8_t mac[6])
{
    size_t i;

    for (i = 0; i < 6; i++) {
        mac[i] = g_nw.mac[i];
    }
}

int net_poll(void)
{
    uint8_t frame[NET_MAX_FRAME];
    struct net_arp a;
    size_t flen = 0;
    int count = 0;
    int r;

    if (!g_nw.ready) return 0;
    for (;;) {
        r = virtio_net_recv(frame, sizeof(frame), &flen);
        if (r <= 0) break;
        count++;
        if (flen > 0 && net_parse_arp(frame, flen, &a) == 0 && !ip_equal(a.sender_ip, g_nw.ip)) {
            arp_cache_put(&g_nw.cache, a.sender_ip, a.sender_mac);
        }
    }
    return count;
}

int net_resolve(const uint8_t ip[4], uint8_t mac[6])
{
    uint8_t req[NET_ARP_FRAME_LEN];
    unsigned attempt;
    unsigned spin;
    size_t n;

    if (!g_nw.ready) return -1;
    if (arp_cache_get(&g_nw.cache, ip, mac) == 0) return 0;

    n = net_build_arp_request(req, sizeof(req), g_nw.mac, g_nw.ip, ip);
    if (n == 0) return -1;
    for (attempt = 0; attempt < RESOLVE_ATTEMPTS; attempt++) {
        if (net_send(req, n) != 0) return -1;
        for (spin = 0; spin < RESOLVE_SPINS; spin++) {
            net_poll();
            if (arp_cache_get(&g_nw.cache, ip, mac) == 0) return 0;
        }
    }
    return -1;
}

static void put_hex_byte(char *out, uint8_t v)
{
    static const char digits[] = "0123456789abcdef";

    out[0] = digits[v >> 4];
    out[1] = digits[v & 0xF];
}

void net_print_mac(const uint8_t mac[6])
{
    char s[18];
    unsigned i;

    for (i = 0; i < 6; i++) {
        put_hex_byte(s + 3 * i, mac[i]);
        if (i < 5) s[3 * i + 2] = ':';
    }
    s[17] = 0;
    kputs(s);
}

void net_print_ip(const uint8_t ip[4])
{
    unsigned i;

    for (i = 0; i < 4; i++) {
        if (i > 0) kputs(".");
        kput_dec(ip[i]);
    }
}
