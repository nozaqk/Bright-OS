# ADR 0022: Boot device in the boot information, layout 4

Status: Proposed (drafted for milestone 0.0.22, roadmap stage 22, Phase B). Pending review.

## Context

ADR 0021 stopped the installer from erasing a FAT boot image, and the boot test showed that this is a
heuristic. A real machine boots from a GUID Partition Table disk with an EFI System partition, whose
first sector is a protective MBR, not a FAT boot sector. The installer could still erase that disk
if the user typed its phrase. The firmware already knows which device the image came from; the kernel
needs that fact to refuse the boot disk exactly.

## Decision

1. **Boot information layout 4** (`docs/interfaces/boot-info-v4.md`, `common/bootinfo.h`). Layout 3
   is extended by 16 bytes at offset 128: `boot_device_kind` (UNKNOWN, OTHER or SATA),
   `boot_pci_dev`, `boot_pci_fn` and `boot_sata_port`. The structure is 144 bytes. Offsets 0 to 127
   are unchanged, so the assembly entry point still reads `stack_top` at offset 48.
2. **Device path reading** (`common/devpath_core.c`, pure, unit tested). It walks the EFI device
   path of the image's device handle and finds a SATA node (type 3, subtype 18). The controller is
   the PCI node immediately before it. A path that is malformed (a node runs past the end, no end
   node, a SATA node without a PCI node before it) yields UNKNOWN. A readable path without a SATA
   node yields OTHER.
3. **Loader** (`boot/bright-boot.c`). It reads the loaded-image protocol, takes its device handle's
   device path, and fills the four fields. If any firmware call fails, the kind stays UNKNOWN.
4. **Kernel** (`kernel/install_disk.c`, `kernel/ahci.c`). The AHCI driver records each disk's PCI
   device, function and port. The installer then:
   - lists the boot disk as `boot disk` and refuses to describe, or erase, it;
   - refuses every erase when the boot device is UNKNOWN, with a message saying so;
   - allows erasing other disks, as before (ADR 0021's FAT rule still applies).
5. **Boot test.** The boot medium is now a GUID Partition Table disk with the FAT image as an EFI
   System partition (`tests/qemu/make_bootdisk.py`). The FAT rule cannot see it, so the boot-device
   check is what protects it. A third disk, a small FAT volume, still tests the FAT rule. The test
   checks the boot disk's checksum before and after the run.

## Not in this stage

- Booting from anything other than SATA is recognised as OTHER only; it is not separately tested.
- Bridges: the driver scans bus 0 only. A SATA controller behind a PCI bridge is never bound, so
  its disks are not listed and cannot be erased. If the boot device sits behind a bridge, the loader
  reports a position on that bus, which matches no bound disk; the boot disk is then not listed at
  all, so it is still not erasable. A later stage must scan bridges before this case is supported.
- Random GUIDs; the boot disk's identity is compared by controller and port, not by GUID.
- Physical hardware. The device path format is the UEFI standard, but firmware differences are
  untested: a machine whose loader device path has an unusual shape is reported UNKNOWN and every
  erase is refused, which is the safe outcome.

## Consequences

- The installer no longer depends on a boot-sector heuristic to protect the boot medium; a real
  GPT boot disk is protected by its controller and port.
- A failure to read the device path blocks all erasing, not just the boot disk. That is deliberate:
  with an unknown boot device, no disk can be proven safe.
- Layout 3 kernels and loaders are incompatible with layout 4; the kernel rejects other layouts,
  so both are updated in the same milestone.
