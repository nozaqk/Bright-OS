/*
 * Pure EFI device path reading (ADR 0022).
 */

#include "devpath_core.h"

#define NODE_HDR      4u
#define PCI_TYPE      1u
#define PCI_SUBTYPE   1u
#define SATA_TYPE     3u
#define SATA_SUBTYPE  18u
#define END_TYPE      0x7Fu
#define END_SUBTYPE   0xFFu

static void set_unknown(struct bootdev *out)
{
    out->kind = BRIGHT_BOOTDEV_UNKNOWN;
    out->pci_dev = 0;
    out->pci_fn = 0;
    out->sata_port = 0;
}

int devpath_boot_device(const uint8_t *path, size_t len, struct bootdev *out)
{
    size_t pos = 0;
    int have_pci = 0;
    uint32_t pci_dev = 0;
    uint32_t pci_fn = 0;
    int have_sata = 0;
    uint32_t sata_port = 0;

    set_unknown(out);
    if (path == NULL) return -1;

    while (pos + NODE_HDR <= len) {
        const uint8_t *n = path + pos;
        size_t nlen = (size_t)n[2] | ((size_t)n[3] << 8);

        if (nlen < NODE_HDR || nlen > len - pos) return -1;

        if (n[0] == END_TYPE && n[1] == END_SUBTYPE) {
            if (have_sata) {
                out->kind = BRIGHT_BOOTDEV_SATA;
                out->pci_dev = pci_dev;
                out->pci_fn = pci_fn;
                out->sata_port = sata_port;
                return 0;
            }
            out->kind = BRIGHT_BOOTDEV_OTHER;
            return 0;
        }
        if (n[0] == PCI_TYPE && n[1] == PCI_SUBTYPE) {
            if (nlen < 6) return -1;
            pci_fn = n[4];
            pci_dev = n[5];
            have_pci = 1;
        } else if (n[0] == SATA_TYPE && n[1] == SATA_SUBTYPE && !have_sata) {
            if (nlen < 10 || !have_pci) return -1;
            sata_port = (uint32_t)n[4] | ((uint32_t)n[5] << 8);
            have_sata = 1;
        }
        pos += nlen;
    }
    /* Ran out of bytes before the end-of-path node. */
    return -1;
}
