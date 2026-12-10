# Boot information, layout 3

Status: Proposed with ADR 0012 (milestone 0.0.12). Supersedes layout 2 (boot-info-v2.md).

Bright Boot passes a `BrightBootInfo` structure to the kernel in `rdi` (sysv_abi) and
the kernel rejects any other layout. Offsets 0 to 95 are identical to layout 2 (see
boot-info-v2.md). Layout 3 appends the framebuffer description. The structure is 128
bytes. Source of truth: `common/bootinfo.h`.

| Offset | Size | Field           | Meaning |
|-------:|-----:|-----------------|---------|
|  0 |  8 | magic           | `"BRIGHTB1"` |
|  8 |  4 | layout          | `3` |
| 12 |  4 | size            | `128` |
| 16 | 12 | os_major/minor/patch | Loader version |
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
|124 |  4 | fb_format       | `0` none, `1` RGB32 (bytes R, G, B, reserved), `2` BGR32 (bytes B, G, R, reserved) |

## Framebuffer rules

- Bright Boot reads the first GOP mode's framebuffer. Only 32-bit pixel formats are
  reported. Bit-mask formats and BLT-only modes leave `fb_base` at zero.
- The kernel maps the framebuffer only if `fb_base` is page aligned and the range does not
  overlap a memory range the kernel maps as RAM. Otherwise the desktop is skipped.
- Pixel format is the only colour information. No gamma, colour space or refresh data is
  passed.
