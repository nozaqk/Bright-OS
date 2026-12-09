#include "exec_core.h"

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

int brx_parse(const uint8_t *file, size_t len, struct brx_info *out)
{
    uint32_t entry;
    uint32_t image_len;
    size_t i;

    if (file == NULL || out == NULL || len < BRX_HEADER_BYTES) return -1;
    if (file[0] != 'B' || file[1] != 'R' || file[2] != 'X' || file[3] != '1') return -1;

    entry = get_le32(file + 4);
    image_len = get_le32(file + 8);
    for (i = 12; i < BRX_HEADER_BYTES; i++) {
        if (file[i] != 0) return -1;
    }
    if (image_len == 0 || image_len > BRX_IMAGE_MAX) return -1;
    if (len != (size_t)BRX_HEADER_BYTES + image_len) return -1;
    if (entry >= image_len) return -1;

    out->entry = entry;
    out->image_len = image_len;
    return 0;
}

size_t brx_build(uint8_t *out, size_t cap, const uint8_t *image, size_t image_len, uint32_t entry)
{
    size_t i;

    if (out == NULL || image == NULL || image_len == 0 || image_len > BRX_IMAGE_MAX) return 0;
    if (entry >= image_len || cap < BRX_HEADER_BYTES + image_len) return 0;

    out[0] = 'B';
    out[1] = 'R';
    out[2] = 'X';
    out[3] = '1';
    put_le32(out + 4, entry);
    put_le32(out + 8, (uint32_t)image_len);
    for (i = 12; i < BRX_HEADER_BYTES; i++) {
        out[i] = 0;
    }
    for (i = 0; i < image_len; i++) {
        out[BRX_HEADER_BYTES + i] = image[i];
    }
    return BRX_HEADER_BYTES + image_len;
}
