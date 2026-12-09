#ifndef BRIGHT_NET_CORE_H
#define BRIGHT_NET_CORE_H

/* Ethernet and ARP logic and the ARP cache (ADR 0009). Pure; host-testable. */

#include <stddef.h>
#include <stdint.h>

#define NET_ETHERTYPE_ARP   0x0806u
#define NET_ETH_HDR_LEN     14u
#define NET_ARP_LEN         28u
#define NET_ARP_FRAME_LEN   42u
#define NET_ARP_OP_REQUEST  1u
#define NET_ARP_OP_REPLY    2u
#define NET_MAX_FRAME       1514u
#define NET_ARP_CACHE_SIZE  4u

struct net_arp {
    uint16_t op;
    uint8_t sender_mac[6];
    uint8_t sender_ip[4];
    uint8_t target_ip[4];
};

struct arp_entry {
    uint8_t ip[4];
    uint8_t mac[6];
    int valid;
};

struct arp_cache {
    struct arp_entry e[NET_ARP_CACHE_SIZE];
    unsigned next;               /* round-robin eviction point */
};

/* Writes a broadcast Ethernet/IPv4 ARP request. Returns 42, or 0 if cap is too small. */
size_t net_build_arp_request(uint8_t *out, size_t cap, const uint8_t my_mac[6],
                             const uint8_t my_ip[4], const uint8_t target_ip[4]);

/* Parses an Ethernet/IPv4 ARP frame. Returns 0 on success, -1 if it is not one. */
int net_parse_arp(const uint8_t *frame, size_t len, struct net_arp *out);

void arp_cache_init(struct arp_cache *c);
void arp_cache_put(struct arp_cache *c, const uint8_t ip[4], const uint8_t mac[6]);

/* Returns 0 and the MAC if the address is cached, else -1. */
int arp_cache_get(const struct arp_cache *c, const uint8_t ip[4], uint8_t mac[6]);

#endif
