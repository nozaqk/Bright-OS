# Boot information contract, layout version 1

Status: implemented for milestone 0.0.1, tested in QEMU. Versioned interface between Bright Boot
and the Bright Kernel (spec §4.3, §21.1). Source of truth: `common/bootinfo.h`.

## Structure

`BrightBootInfo` is passed by Bright Boot to the kernel entry point in `%rdi` using the System V
x86-64 calling convention. Bright Boot allocates it in loader-owned memory, which remains valid after
`ExitBootServices`.

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 8 | `magic` | `0x4252494748544231` ("BRIGHTB1") |
| 8 | 4 | `layout` | Layout version; 1 for this document |
| 12 | 4 | `size` | `sizeof(BrightBootInfo)`, 80 bytes for layout 1 (corrected in 0.0.2) |
| 16 | 4 | `os_major` | Bright OS major version of the loader |
| 20 | 4 | `os_minor` | Bright OS minor version of the loader |
| 24 | 4 | `os_patch` | Bright OS patch version of the loader |
| 28 | 4 | reserved | Zero |
| 32 | 8 | `kernel_load_addr` | Physical address of the kernel image; 0x200000 |
| 40 | 8 | `kernel_size` | Bytes read from `\BRIGHT\KERNEL.BIN` |
| 48 | 8 | `stack_top` | Top of the loader-allocated kernel stack, 16-byte aligned |
| 56 | 8 | `mem_total_bytes` | Sum of all memory-map descriptors reported by firmware |
| 64 | 8 | `mem_usable_bytes` | Conventional plus boot-services memory in the map |
| 72 | 8 | `mem_map_entries` | Number of memory-map descriptors |

`mem_total_bytes` includes firmware-reserved address space, so it can be much larger than installed
RAM. Treat `mem_usable_bytes` as the figure for allocation planning.

## Loader behaviour

1. Read `\BRIGHT\KERNEL.BIN` from the EFI System Partition, up to 16 MiB.
2. Allocate pages at exactly 0x200000 and read the image there.
3. Allocate a 16 KiB stack anywhere in memory.
4. Fill the structure, fetch the memory map, and call `ExitBootServices`, retrying if the map key is stale.
5. Jump to 0x200000 with `%rdi` set to the structure.

## Kernel behaviour

`kernel/entry.S` halts if `%rdi` is NULL and otherwise loads `stack_top` into `%rsp`. `kmain` checks
the magic, layout, size, load address and kernel size, and calls `kpanic` on any mismatch. Bright
Kernel 0.0.1 does not rely on `.bss`; the linker script enforces this.

## Not part of layout 1

- Integrity or signature data for the kernel image (open decision, spec §4.3).
- Framebuffer, ACPI and firmware tables.
- Command line or boot configuration.
- Any field that depends on hardware not yet validated.
