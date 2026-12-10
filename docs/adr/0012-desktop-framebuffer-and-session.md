# ADR 0012: Desktop framebuffer, window stack and scripted session

Status: Proposed (drafted for milestone 0.0.12, roadmap stage 12). Pending review.

## Context

Stage 12 asks for a native graphics and windowing foundation, a shell and a basic session.
Until now Bright OS has no graphics output: all results go to the serial port. UEFI provides
the Graphics Output Protocol (GOP), which describes a linear framebuffer that Bright Boot can
read before it exits boot services. The kernel has page tables, a scheduler and a validated
boot-information contract, so a framebuffer can be mapped and drawn to.

No font data is available in the repository, and no keyboard or pointer driver exists yet.
This stage therefore does not render text and does not accept input. Those are stated
limitations, not claimed features.

## Decision

1. **Boot-information layout 3.** Bright Boot appends framebuffer fields after the 96 bytes of
   layout 2: base, size, width, height, pitch (bytes per scan line) and pixel format. The
   layout is 128 bytes. A zero base means no framebuffer. The kernel accepts only layout 3.
   The contract is in `docs/interfaces/boot-info-v3.md`.
2. **Pixel formats.** Only 32-bit formats are used: `BGR` (blue in the lowest byte) and `RGB`.
   Other GOP formats, including bit-mask formats, are reported as no framebuffer.
3. **Framebuffer mapping.** The kernel maps the framebuffer pages as writable, NX and
   uncached (PCD|PWT), like LAPIC registers (ADR 0004). The mapping is refused, and the desktop
   is skipped with a message, if the framebuffer overlaps any RAM range of the normalized map.
4. **Window stack (pure, host-testable).** `kernel/gfx_core.c` holds rectangle intersection,
   point containment, colour packing and a fixed-capacity z-ordered window stack (8 windows)
   with add, raise, remove and topmost hit testing. It includes no kernel headers.
5. **Drawing (kernel).** `kernel/gfx.c` clips rectangles to the surface and writes 32-bit pixels
   directly to the framebuffer. There is no back buffer. Every pixel write is a volatile store.
6. **Scripted session (kernel).** `kernel/desktop.c` draws a background, a taskbar and two
   windows with title strips, then raises one window and tests hit testing. It checks pixels by
   reading them back. The session is a fixed script, not an interactive shell. It requires at
   least 640x480; smaller modes are skipped.
7. **Not in this stage.** Text rendering, fonts, keyboard and pointer input, cursor, window
   content from applications, and display mode selection. A real desktop needs them. They are
   deferred to later stages and are not claimed here.

## Consequences

- Boot-information layout 3 changes the loader and the kernel together. Both are built from
  this tree, so no old loader is supported.
- QEMU with OVMF provides a GOP framebuffer through its standard VGA device. The self-test
  checks what the kernel wrote, not what a display showed. Visual output on real hardware is
  untested and is not claimed.
- The uncached mapping makes drawing slow. This is acceptable for a few rectangles and would
  need a back buffer and write-combining for real use.
- Without a framebuffer the boot still completes and prints that the desktop was skipped.

## Verification

- `make unit`: gfx_core tests (intersection, clipping, colour packing, stack order, hit testing,
  full-stack and bad-argument errors).
- `make all` with no warnings.
- `tests/qemu/run.sh` at 256 MiB and `QEMU_MEM=2G`: the boot log reports layout 3, the framebuffer
  mode, the pixel self-test and the window stack check before the final halt.
