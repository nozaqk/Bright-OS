# ADR 0008: Block devices, storage and the first filesystem

Status: Proposed (drafted for milestone 0.0.8, roadmap stage 8). Pending review.

## Context

Stage 8 requires block-device interfaces, a filesystem prototype and recovery tests.
Open decision 9 (filesystem format and on-disk layout) must be recorded. The kernel
can enumerate devices and bind a virtio entropy driver (ADR 0007), but has no block
device and no persistent storage.

## Decision

1. **Block device interface.** `block.h` exposes sector-granular `block_read`,
   `block_write` and `block_capacity` for 512-byte sectors. Callers never touch the
   driver. The layer validates sector numbers against the device capacity.
2. **Driver: virtio-blk, legacy transport, polling.** Vendor `0x1AF4`, device
   `0x1001`. One request uses three descriptors: a 16-byte device-readable header
   (type, sector), a 512-byte data buffer (device-writable for reads), and a
   one-byte device-writable status. Configuration capacity is read at offset `0x14`,
   or `0x18` when MSI-X is enabled. The driver detects MSI-X from the PCI capability
   list.
3. **Shared virtio transport.** Queue setup, descriptor access, submission, polling
   and device status handling move into `virtio.c`. The entropy driver is updated to
   use it, and its behaviour is unchanged.
4. **Filesystem "BFS" (prototype).** Sector 0 and sector 1 each hold a full copy of
   the superblock. Each superblock holds a generation number, up to 15 directory
   entries (16-byte name, size, start sector), and a CRC-32 over its first 508
   bytes. Files occupy contiguous sectors. Data starts at sector 2.
5. **Crash-safe commit.** A write first places file data in free sectors, then writes
   a new superblock whose generation is one higher, into the slot given by
   `generation mod 2`. The write of that superblock is the commit point. The previous
   committed superblock stays intact in the other slot until the next commit. On
   mount, both slots are read, invalid ones and ones pointing outside the device are
   rejected, and the highest valid generation wins. Sectors not reachable from the
   chosen superblock are free.
6. **Free space.** Free sectors are derived at mount from the chosen superblock's
   extents. Nothing is persisted separately. Free-space accounting therefore cannot
   disagree with the directory.

## Consequences

- Any power loss before the superblock write leaves the old state. Any power loss
  during the superblock write leaves a bad CRC in that slot, so mount falls back to
  the other slot.
- The format is deliberately small: one directory, contiguous files, no journal, no
  growth beyond 4096 sectors (2 MiB) for the bitmap. It is a prototype, not a
  permanent format.
- Writes are not synchronous with respect to the device cache. The driver does not
  negotiate flush. Recovery guarantees hold only for a device that completes writes
  in order, which QEMU provides; real hardware needs a flush (not implemented).

## Security implications

- The filesystem does not authenticate content. A tampered disk with a valid CRC is
  accepted. A keyed checksum or signed superblock belongs with the security platform
  (stage 16).
- Names are bounded to 15 bytes. Lengths and sector ranges are checked before any
  copy, so a corrupt superblock cannot send a read outside the device.
- Only the kernel accesses the block device. User processes get no storage access yet.

## Open questions

1. Flush and write-barrier support (virtio VIRTIO_BLK_F_FLUSH).
2. Growth beyond 4096 sectors; extents and free-space bitmap persistence.
3. Directories, permissions and multiple volumes.
4. Replacing CRC-32 with a keyed or cryptographic checksum for integrity against tampering.

## Validation plan

- Host unit tests: CRC-32 known value, superblock encode/decode round trip, rejection
  of bad magic, version and CRC, and first-fit free-run search.
- QEMU boot test with a fresh 4 MiB disk and `-device virtio-blk-pci,vectors=0,disable-modern=on` (legacy transport only, MSI-X off):
  format, commit, an uncommitted write that must stay invisible after remount, a
  corrupted newest superblock that must fall back to the previous generation, and a
  final write and read-back.
