# ADR 0021: Disk selection, several SATA disks, and a refusal for FAT boot media

Status: Proposed (drafted for milestone 0.0.21, roadmap stage 21, Phase B). Pending review.

## Context

ADR 0020 installed to the first SATA disk the kernel bound, with no choice. Testing it showed two
problems. First, a machine with more than one disk has no way to pick the right one. Second, the
boot medium itself appeared as an installable disk: the FAT image that holds the kernel is an
attached disk, so a user could erase the medium they booted from. A machine can also hold
several AHCI controllers whose register blocks sit close together, and the driver assumed one.

## Decision

1. **Several disks.** The AHCI driver binds every SATA disk on every controller, up to four, and
   numbers them in discovery order (`disk 0`, `disk 1`, ...). Each disk has its own DMA buffers. The
   controller's register pages are mapped individually; a page shared with an earlier controller is
   reused, not mapped twice. A controller whose registers cannot be mapped is skipped with a message,
   not treated as a fatal error.
2. **Choosing a disk.** `disks` lists every disk and its partitions. `install` with no argument
   explains the choice. `install N` describes disk N: its model, size and partitions, which an
   erase would remove, and the phrase to type. Nothing is written by these two forms.
3. **The phrase names the disk.** The confirmation is `erase disk N MODEL SECTORS`, matched
   ignoring case and outer spaces. A phrase for one disk cannot erase another, even if the other has
   the same model and size. ADR 0020's layout and write gate are unchanged.
4. **FAT boot media are never erased.** A disk whose first sector is a FAT boot sector with no
   partition table (sector 0 has the 0x55AA signature, no protective MBR, and "FAT" in the boot
   sector's file system type field) is listed as `holds a FAT volume: not erasable by this
   installer`. Its phrase is refused even if typed exactly. This is a heuristic, and it is the only
   guard against erasing the medium the kernel was loaded from.
5. **Other disks are untouched.** A disk without a valid partition table is listed as such, and its
   self-test is skipped. A boot that finds a disk without a test partition does not stop.
6. **Boot test.** It attaches a second disk (4096 sectors, zeroed). The session runs `install 1`,
   a wrong-size phrase for disk 0, and a phrase for the FAT medium, each of which must write nothing.
   The host-side check then confirms that the second disk is still all zeros.

## Not in this stage

- A guard that identifies the boot disk exactly, from the boot loader's device path. The FAT
  heuristic covers the QEMU boot image, but a real machine boots from a GPT ESP, which the
  heuristic does not recognise; there the installer relies on the partition listing and the phrase.
  Passing the boot device through boot information is the proper fix and is left for a later stage.
- A menu. The commands are typed; there is no pointer and no separate installer screen.
- More than four disks, hot plug, and removable media.
- Physical hardware. Tested in QEMU with two emulated AHCI controller ports and a third disk.

## Consequences

- A machine with several disks can be installed to deliberately, after `disks` shows which is which.
- On a real machine booted from a GPT disk, the installer will list that disk's partitions, and a
  user who types its phrase erases it. The partition listing is the only information shown before
  that. This is the main risk left open by this stage; it is documented rather than solved.
- The FAT heuristic is narrow: it protects the QEMU boot image, not a real ESP.
