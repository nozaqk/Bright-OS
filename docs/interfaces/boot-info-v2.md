# Boot information contract, layout version 2

Status: implemented for milestone 0.0.2, tested in QEMU at 256 MiB and 2 GiB.
Source of truth: `common/bootinfo.h` and `common/memmap.h`. Layout 1 is in
`boot-info-v1.md`. Layout 2 adds a normalized physical memory map (ADR 0002).

## BrightBootInfo (96 bytes)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 8 | `magic` | `0x4252494748544231` ("BRIGHTB1") |
| 8 | 4 | `layout` | 2 |
| 12 | 4 | `size` | `sizeof(BrightBootInfo)`, 96 |
| 16 | 4 | `os_major` | Loader version |
| 20 | 4 | `os_minor` | Loader version |
| 24 | 4 | `os_patch` | Loader version |
| 28 | 4 | reserved | Zero |
| 32 | 8 | `kernel_load_addr` | 0x200000 |
| 40 | 8 | `kernel_size` | Bytes read from `\BRIGHT\KERNEL.BIN` |
| 48 | 8 | `stack_top` | Top of loader-allocated stack, 16-byte aligned (read by `kernel/entry.S`) |
| 56 | 8 | `mem_total_bytes` | Sum of all raw firmware descriptors (includes MMIO) |
| 64 | 8 | `mem_usable_bytes` | Sum of `BRIGHT_MEM_USABLE` ranges in the normalized map |
| 72 | 8 | `mem_map_entries` | Raw firmware descriptor count |
| 80 | 8 | `ranges_addr` | Physical address of the normalized `BrightMemRange[]` |
| 88 | 4 | `ranges_count` | Entries in that array |
| 92 | 4 | `range_size` | `sizeof(BrightMemRange)`, 24 |

## BrightMemRange (24 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | `base`: page-aligned physical start |
| 8 | 8 | `length`: page-aligned, non-zero |
| 16 | 4 | `type`: see below |
| 20 | 4 | reserved, zero |

Types, in restrictiveness order (higher wins when firmware ranges overlap):

| Value | Name | Meaning |
|---|---|---|
| 1 | USABLE | Free for the frame allocator (firmware conventional memory only) |
| 2 | LOADER | Bright Boot, kernel image, stack, boot info, map buffers |
| 3 | ACPI_RECLAIM | Reclaimable ACPI tables |
| 4 | ACPI_NVS | ACPI non-volatile storage |
| 5 | RESERVED | Firmware, runtime services, MMIO, all of [0, 1 MiB) |
| 6 | BAD | Reported defective |

0 is never emitted.

## Normalization (loader, `bright_memmap_normalize`)

- Ranges are aligned inward to whole 4 KiB pages. Empty ranges are dropped.
- [0, 1 MiB) is always RESERVED.
- Overlaps resolve to the most restrictive type.
- Output is sorted, non-overlapping, and equal-type neighbours are merged.
- Overflowing `base + length` is clamped.

## Deviation from ADR 0002 draft

ADR 0002 proposed counting boot-services code and data as usable. Layout 2
does not. Those regions are LOADER, because firmware may keep paging structures
there, and reclaiming them could overwrite live page tables. Only conventional
memory is USABLE. Revisit once the kernel owns its page tables.

## Kernel validation (`bright_memmap_validate`)

The kernel rejects the boot info (kpanic) if:
- magic, layout, or size mismatch;
- `ranges_addr` is zero, `ranges_count` is zero, or `range_size` is not 24;
- any range has zero length, unaligned base or length, a type outside 1..6,
  or overlaps or precedes the previous range.

## Loader allocation rule

All buffers for the map are allocated before the final `GetMemoryMap`
(`prepare_map_buffers`), with 32 descriptors of slack. Normalization does not
allocate. So the map key stays valid through `ExitBootServices`. A stale key
retries up to 4 times.
