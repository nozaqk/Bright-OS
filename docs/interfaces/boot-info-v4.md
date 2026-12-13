# Boot information, layout 4

Status: Proposed with ADR 0022 (milestone 0.0.22). Supersedes layout 3 (boot-info-v3.md).

Bright Boot passes a `BrightBootInfo` structure to the kernel in `rdi` (sysv_abi) and the kernel
rejects any other layout. Offsets 0 to 127 are identical to layout 3 (see boot-info-v3.md). Layout 4
appends the boot device, so the installer can refuse to erase the medium the kernel was loaded from.
The structure is 144 bytes. Source of truth: `common/bootinfo.h`.

| Offset | Size | Field           | Meaning |
|-------:|-----:|-----------------|---------|
|  0 |  8 | magic           | `"BRIGHTB1"` |
|  8 |  4 | layout          | `4` |
| 12 |  4 | size            | `144` |
| 16 |  4 | os_major        | Loader version |
| 20 |  4 | os_minor        | |
| 24 |  4 | os_patch        | |
| 28 |  4 | reserved0       | zero |
| 32 |  8 | kernel_load_addr | `0x200000` |
| 40 |  8 | kernel_size     | bytes read from KERNEL.BIN |
| 48 |  8 | stack_top       | 16-byte aligned, stack grows down |
| 56 |  8 | mem_total_bytes | |
| 64 |  8 | mem_usable_bytes | |
| 72 |  8 | mem_map_entries | raw firmware descriptor count |
| 80 |  8 | ranges_addr     | physical address of `BrightMemRange[]` |
| 88 |  4 | ranges_count    | |
| 92 |  4 | range_size      | `sizeof(BrightMemRange)` (24) |
| 96 |  8 | fb_base         | physical address of pixel 0; `0` means no framebuffer |
|104 |  8 | fb_size         | bytes of framebuffer memory from fb_base |
|112 |  4 | fb_width        | pixels |
|116 |  4 | fb_height       | pixels |
|120 |  4 | fb_pitch        | bytes per scan line |
|124 |  4 | fb_format       | `BRIGHT_FB_*` |
|128 |  4 | boot_device_kind | `BRIGHT_BOOTDEV_UNKNOWN` (0), `_OTHER` (1), or `_SATA` (2) |
|132 |  4 | boot_pci_dev    | PCI device of the boot SATA controller (SATA kind only) |
|136 |  4 | boot_pci_fn     | PCI function of the boot SATA controller (SATA kind only) |
|140 |  4 | boot_sata_port  | SATA port the image was loaded from (SATA kind only) |

## Meaning of boot_device_kind

- `UNKNOWN`: the loader could not read the device path of the image's device handle. The kernel
  must treat every disk as possibly the boot disk.
- `OTHER`: the path is readable and does not go through a SATA port (for example USB or virtio). No
  SATA disk is the boot disk.
- `SATA`: the path goes through a SATA node; `boot_pci_dev`, `boot_pci_fn` and `boot_sata_port`
  identify the port. The kernel matches them against the controller and port it bound.

The loader derives these from the device path of the image's device handle (see
`common/devpath_core.c`). Bytes 128 to 143 are zero in layouts 3 and earlier, so a layout 4 kernel
must read the kind, not infer the boot device from absent fields.
