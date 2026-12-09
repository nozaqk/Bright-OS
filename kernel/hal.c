#include "hal.h"

#include "kprint.h"
#include "virtio_blk.h"
#include "virtio_net.h"
#include "virtio_rng.h"

/* Non-zero magic keeps this in .data (the kernel must not use .bss). */
static struct {
    uint64_t magic;
    BrightPmm *pmm;
} g_hal = { .magic = 0x48414C0000000001ULL };

static const struct bright_driver g_drivers[] = {
    { "virtio-rng", VIRTIO_VENDOR_ID, VIRTIO_RNG_DEVICE_LEGACY, virtio_rng_probe },
    { "virtio-blk", VIRTIO_VENDOR_ID, VIRTIO_BLK_DEVICE_LEGACY, virtio_blk_probe },
    { "virtio-net", VIRTIO_VENDOR_ID, VIRTIO_NET_DEVICE_LEGACY, virtio_net_probe },
};

#define DRIVER_COUNT (sizeof(g_drivers) / sizeof(g_drivers[0]))

void hal_init(BrightPmm *pmm)
{
    g_hal.pmm = pmm;
}

BrightPmm *hal_pmm(void)
{
    return g_hal.pmm;
}

size_t hal_probe_pci(const struct pci_dev *devs, size_t n)
{
    size_t i;
    size_t k;
    size_t bound = 0;

    for (i = 0; i < n; i++) {
        for (k = 0; k < DRIVER_COUNT; k++) {
            const struct bright_driver *drv = &g_drivers[k];

            if (devs[i].vendor != drv->vendor || devs[i].device != drv->device) {
                continue;
            }
            if (drv->probe(&devs[i]) == 0) {
                kputs("driver: ");
                kputs(drv->name);
                kputs(" bound to bus ");
                kput_dec(devs[i].bus);
                kputs(" dev ");
                kput_dec(devs[i].dev);
                kputs(" fn ");
                kput_dec(devs[i].fn);
                kputs("\n");
                bound++;
            }
        }
    }
    return bound;
}
