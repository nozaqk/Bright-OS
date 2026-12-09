#include "pci.h"

#include "ioport.h"
#include "pci_core.h"

#define PCI_REG_ID       0x00
#define PCI_REG_COMMAND  0x04
#define PCI_REG_CLASS    0x08
#define PCI_REG_HEADER   0x0C
#define PCI_REG_BAR0     0x10
#define PCI_REG_IRQ      0x3C
#define PCI_HEADER_MULTI 0x80

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off)
{
    io_out32(PCI_CONFIG_ADDRESS, pci_config_address(bus, dev, fn, off));
    return io_in32(PCI_CONFIG_DATA);
}

void pci_write32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t value)
{
    io_out32(PCI_CONFIG_ADDRESS, pci_config_address(bus, dev, fn, off));
    io_out32(PCI_CONFIG_DATA, value);
}

size_t pci_scan(struct pci_dev *out, size_t cap)
{
    size_t n = 0;
    unsigned dev;
    unsigned fn;

    for (dev = 0; dev < 32; dev++) {
        for (fn = 0; fn < 8; fn++) {
            uint32_t id = pci_read32(0, (uint8_t)dev, (uint8_t)fn, PCI_REG_ID);
            uint32_t hdr;
            uint32_t cls;
            unsigned i;

            if ((id & 0xFFFF) == 0xFFFF) {
                if (fn == 0) break;   /* no device at this slot */
                continue;
            }
            hdr = pci_read32(0, (uint8_t)dev, (uint8_t)fn, PCI_REG_HEADER);

            if (n < cap) {
                struct pci_dev *d = &out[n++];
                cls = pci_read32(0, (uint8_t)dev, (uint8_t)fn, PCI_REG_CLASS);
                d->bus = 0;
                d->dev = (uint8_t)dev;
                d->fn = (uint8_t)fn;
                d->vendor = (uint16_t)(id & 0xFFFF);
                d->device = (uint16_t)(id >> 16);
                d->class_code = (uint8_t)(cls >> 24);
                d->subclass = (uint8_t)(cls >> 16);
                d->prog_if = (uint8_t)(cls >> 8);
                d->header_type = (uint8_t)((hdr >> 16) & 0x7F);
                for (i = 0; i < 6; i++) {
                    d->bar[i] = (d->header_type == 0)
                        ? pci_read32(0, (uint8_t)dev, (uint8_t)fn, (uint8_t)(PCI_REG_BAR0 + 4 * i))
                        : 0;
                }
                d->irq_line = (d->header_type == 0)
                    ? (uint8_t)(pci_read32(0, (uint8_t)dev, (uint8_t)fn, PCI_REG_IRQ) & 0xFF)
                    : 0;
            }

            /* Only function 0 can be single-function: other functions exist only if the multi bit is set. */
            if (fn == 0 && !(((hdr >> 16) & 0xFF) & PCI_HEADER_MULTI)) break;
        }
    }
    return n;
}

int pci_msix_enabled(uint8_t bus, uint8_t dev, uint8_t fn)
{
    uint32_t status = pci_read32(bus, dev, fn, PCI_REG_COMMAND) >> 16;
    uint32_t ptr;
    unsigned hops;

    if (!(status & 0x0010)) return 0;   /* no capability list */
    ptr = pci_read32(bus, dev, fn, 0x34) & 0xFF;
    for (hops = 0; ptr != 0 && hops < 48; hops++) {
        uint32_t w = pci_read32(bus, dev, fn, (uint8_t)(ptr & 0xFC));
        if ((w & 0xFF) == 0x11) {                 /* MSI-X capability */
            return ((w >> 31) & 1) != 0;          /* enable bit, bit 15 of the control word */
        }
        ptr = (w >> 8) & 0xFF;
    }
    return 0;
}
