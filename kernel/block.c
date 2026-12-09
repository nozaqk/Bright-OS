#include "block.h"

#include "virtio_blk.h"

uint64_t block_capacity(void)
{
    return virtio_blk_capacity();
}

int block_read(uint64_t sector, uint8_t *buf)
{
    if (buf == NULL || sector >= block_capacity()) return -1;
    return virtio_blk_read(sector, buf);
}

int block_write(uint64_t sector, const uint8_t *buf)
{
    if (buf == NULL || sector >= block_capacity()) return -1;
    return virtio_blk_write(sector, buf);
}
