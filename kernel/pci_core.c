#include "pci_core.h"

uint32_t pci_config_address(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off)
{
    return 0x80000000u | ((uint32_t)bus << 16) | (((uint32_t)dev & 0x1F) << 11) |
           (((uint32_t)fn & 0x07) << 8) | ((uint32_t)off & 0xFC);
}

int pci_bar_is_io(uint32_t bar)
{
    return (bar & 1u) != 0;
}

uint16_t pci_bar_io_base(uint32_t bar)
{
    return (uint16_t)(bar & 0xFFFCu);
}
