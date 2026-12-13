# ADR 0019: SATA disks through AHCI, GPT reading and a write gate

Status: Proposed (drafted for milestone 0.0.19, roadmap stage 19, Phase B). Pending review.

## Context

Until now every disk was a virtio-blk device in QEMU, and the volume (ADR 0008) was the only
storage Bright OS used. The plan for a real installer needs to find disks the way physical PCs
expose them, read their partition tables, and never write to a disk without an explicit
confirmation. The first step is SATA through AHCI, the standard controller on desktop and laptop
hardware, plus the GUID Partition Table (GPT) that UEFI firmware reads.

## Decision

1. **AHCI driver** (`kernel/ahci.c`). The controller is found by PCI class (01:06:01). Its register
   block (BAR 5) is mapped uncached, no-execute, read-write by the kernel before the driver runs.
   The driver enables memory space and bus mastering, turns on AHCI mode, and binds the first
   implemented port that reports a present, active device with the SATA signature. It runs polled:
   one 512-byte sector per command, one physical-region entry, and a cache flush after every write.
   Errors come from the task file, the interrupt status error bit, or a spin limit.
2. **Identify.** IDENTIFY DEVICE gives the sector count (LBA48 words 100-103, or LBA28 as a fallback)
   and the model string (words 27-46, byte-swapped and trimmed).
3. **GPT reading** (`kernel/gpt_core.c`, pure, unit tested; `kernel/gpt.c`). The primary header at
   LBA 1 must carry the signature, revision 1.0, a header CRC-32 that verifies, sane entry geometry
   (1 to 128 entries of 128 to 512 bytes), and an alternate header in the disk's last sector. The
   entry array must match its CRC. Used entries are reported with their first and last sector and
   their name (the low byte of each UTF-16 unit).
4. **Write gate.** `gpt_write_allowed` returns true only for a range lying entirely inside a
   partition named `BRIGHT-TEST`. The partition table, the backup table and every other partition are
   refused. Every write from the disk self-test goes through `gpt_safe_write`. Reads are not gated.
   This is the only write path in this stage. A disk without that partition is read-only.
5. **Self-test** (`disk_selftest`). Finds the test partition, checks its marker sector, confirms
   that a write to LBA 0 is refused, and round-trips a pattern through the sector after the marker.
   The disk image is created fresh by `tests/qemu/make_sata.py` for every boot test run.

## Not in this stage

- The installer. Installing onto a real disk needs a menu, the disk's size and model shown to the
  user, and an explicit typed confirmation before any partition or format write. That is the next
  stage. The write gate above is a narrow stand-in, not the confirmation flow.
- Interrupt-driven completion, NCQ, hot plug, port multipliers, more than one disk, and ATAPI devices.
- Creating partitions or writing a GPT. The driver only reads them. The test partition is built by
  the test image generator, not by the kernel.
- The backup GPT: only its presence in the last sector is checked, not its contents.
- Physical hardware. Tested in QEMU with an emulated AHCI controller and an IDE-compatible disk.
  Real controllers may differ in timing and reset behaviour and are untested.

## Consequences

- Bright OS can identify and read a SATA disk and its partition table under QEMU.
- The kernel can write to a disk only inside a partition the test image named `BRIGHT-TEST`. A real
  disk never has that name by accident, so no user data is at risk from this stage, but that is a
  property of the test, not an installer safety guarantee.
- The boot test depends on `python3` and creates a 4 MiB SATA image in the build directory.
