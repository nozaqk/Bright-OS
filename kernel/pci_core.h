#ifndef BRIGHT_PCI_CORE_H
#define BRIGHT_PCI_CORE_H

/* PCI configuration-space encoding (mechanism 1) and BAR decoding. Pure; host-testable. */

#include <stdint.h>

#define PCI_CONFIG_ADDRESS 0x0CF8
#define PCI_CONFIG_DATA    0x0CFC

/* Address for a 32-bit configuration register: enable bit, bus, device, function, register. */
uint32_t pci_config_address(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);

/* Nonzero if the BAR is an I/O-space BAR. */
int pci_bar_is_io(uint32_t bar);

/* Base port of an I/O BAR. */
uint16_t pci_bar_io_base(uint32_t bar);

#endif
