#ifndef BRIGHT_NET_H
#define BRIGHT_NET_H

/* Network layer: static configuration, ARP resolution over the virtio-net driver (ADR 0009). */

#include <stddef.h>
#include <stdint.h>

/* Binds the first network device and reads its MAC. Returns 0, or -1 if none is bound. */
int net_init(void);

void net_mac(uint8_t mac[6]);

/* Processes pending received frames, learning ARP senders. Returns the number of frames seen. */
int net_poll(void);

/* Resolves an IPv4 address to a MAC via ARP, retrying a bounded number of times. Returns 0 or -1. */
int net_resolve(const uint8_t ip[4], uint8_t mac[6]);

void net_print_mac(const uint8_t mac[6]);
void net_print_ip(const uint8_t ip[4]);

#endif
