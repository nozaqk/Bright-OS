#ifndef BRIGHT_EXEC_CORE_H
#define BRIGHT_EXEC_CORE_H

/*
 * BRX1 executable format (ADR 0010). Pure; host-testable.
 *
 * Layout: 16-byte header, then the image. The header holds the magic "BRX1",
 * the entry offset (little-endian u32, inside the image), the image length
 * (little-endian u32, at most one page), and 4 reserved bytes that must be zero.
 * The image is position-dependent and is mapped at the start of the process's code page.
 */

#include <stddef.h>
#include <stdint.h>

#define BRX_HEADER_BYTES 16u
#define BRX_IMAGE_MAX    4096u

struct brx_info {
    uint32_t entry;
    uint32_t image_len;
};

/* Validates a whole file. Returns 0 and fills out, or -1 if it is not a well-formed BRX1 file. */
int brx_parse(const uint8_t *file, size_t len, struct brx_info *out);

/* Writes a header and image into out. Returns the total length, or 0 if the image is unusable or cap is small. */
size_t brx_build(uint8_t *out, size_t cap, const uint8_t *image, size_t image_len, uint32_t entry);

#endif
