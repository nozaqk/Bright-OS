#ifndef BRIGHT_BLOCK_H
#define BRIGHT_BLOCK_H

/* Sector-granular block layer (ADR 0008). Validates sectors before the driver is called. */

#include <stdint.h>

#define BLOCK_SECTOR_SIZE 512u

/* Returns 0 on success, -1 on a bad sector, bad buffer or device error. */
int block_read(uint64_t sector, uint8_t *buf);
int block_write(uint64_t sector, const uint8_t *buf);

/* Capacity in sectors, or 0 if no block device is bound. */
uint64_t block_capacity(void);

#endif
