# ADR 0020: Disk installer with a typed confirmation

Status: Proposed (drafted for milestone 0.0.20, roadmap stage 20, Phase B). Pending review.

## Context

ADR 0019 added SATA disks and a GUID Partition Table reader, with writes limited to a partition
named BRIGHT-TEST. An installer must be able to lay out a real disk, but a disk write that erases
data must never happen without the user's explicit, informed confirmation (README section 13).
This stage adds the first installer: it creates the partition layout on the SATA disk and checks
it by reading it back. It does not yet make the disk bootable.

## Decision

1. **Confirmation.** `install` with no argument prints the disk's model and sector count and the
   exact phrase to type: `install erase MODEL SECTORS`. Nothing is written without a matching
   phrase. Matching ignores case and outer spaces; inner spacing must match. A wrong phrase writes
   nothing and says so. The phrase names the disk, so a confirmation for one disk cannot be used
   on another with a different model or size.
2. **Permission.** The install runs as the `installer` subject of the default policy (ADR 0016),
   which gains the new `DISK_WRITE` operation. A subject without it is refused and the refusal is
   audited. Each install is audited before the first write.
3. **Layout** (`gpt_build` and `disk_plan`, pure, unit tested). A protective MBR, a primary and a
   backup GUID Partition Table with CRCs, and two partitions:
   - `BRIGHT-ESP`: sectors 2048..4095 (1 MiB), type EFI System, reserved for the boot files. It is
     not formatted yet.
   - `BRIGHT-VOL`: sectors 4096 to the last usable sector, a Bright project type. It is not
     formatted yet; a marker sector `BRIGHT-INSTALL` at its first sector identifies an install.
   The disk must have at least 8192 sectors. GUIDs are derived from the sector count and the entry
   index, not random; this is deterministic and documented as such.
4. **Write gate** (`disk_install_write_allowed`). The install writes only the table regions (LBA 0,
   1, 2..33, and the last 33 sectors) and the marker sector. Nothing else on the disk is written by
   the installer, and the writes after confirmation are the only destructive path in the kernel.
5. **Order.** Backup entries, backup header, primary entries, primary header, marker, and the
   protective MBR last. A failure partway through can leave a mixed table; that is a known limit
   (no atomic table update exists on this disk), and the read-back check reports it.
6. **Verification.** After the writes the kernel reads the table back through the same CRC-checked
   reader, checks the two names and first sectors, and reads the marker. A host-side parser,
   `tests/qemu/check_sata.py`, checks the image independently after the boot test.
7. **Commands.** `disks` lists the disk and its partitions (read-only). `install [phrase]` installs
   as described above.

## Not in this stage

- Bootable media: the ESP is empty and nothing copies `BOOTX64.EFI` or the kernel onto it. Creating
  a FAT file system and copying the boot files are the next steps for the installer.
- Formatting the volume with the Bright file system (ADR 0008). The volume is only marked.
- Choosing the disk. The installer targets the first SATA disk bound; there is no menu, and a
  machine with several SATA disks is not safe to install to yet (see Consequences).
- Random GUIDs, a full backup-table content check, and atomic table replacement.
- Physical hardware. Tested in QEMU with an emulated AHCI controller and disk.
- Installing from a running system: the install runs from the shell of the boot being tested.

## Consequences

- A user can, on a QEMU disk, erase it and lay out a Bright partition table after typing the
  confirmation phrase; the result is checked by the kernel and by an independent host parser.
- Real disks are untested. The installer targets the first SATA disk the kernel binds. On a machine
  with more than one disk, that may not be the disk the user means, and nothing in this stage shows
  a choice. Until a disk selection step exists, the installer must not be run on a machine whose
  data disks are attached. The confirmation phrase names the chosen disk's model and size, which
  identifies it only if the user has checked it.
