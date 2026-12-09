#ifndef BRIGHT_SHA256_H
#define BRIGHT_SHA256_H

/* SHA-256 (FIPS 180-4). Pure; used for package and catalogue digests (ADR 0011). */

#include <stddef.h>
#include <stdint.h>

struct sha256_ctx {
    uint32_t h[8];
    uint64_t bytes;
    uint8_t buf[64];
    size_t blen;
};

void sha256_init(struct sha256_ctx *c);
void sha256_update(struct sha256_ctx *c, const uint8_t *data, size_t len);
void sha256_final(struct sha256_ctx *c, uint8_t out[32]);

/* One-shot digest. */
void sha256(const uint8_t *data, size_t len, uint8_t out[32]);

#endif
