# ADR 0003: Virtual memory and kernel-owned page tables

- Status: Proposed. Requires human review before any implementation (spec §19.3, §20.2).
- Date: 2026-12-08
- Depends on: ADR 0002 (physical memory), `docs/interfaces/boot-info-v2.md`
- Scope: x86-64 4-level paging owned by the kernel. Not included: user address spaces,
  swap, copy-on-write, demand paging policy, heap allocator.

## Context

Bright Kernel 0.0.2 runs on the page tables the firmware left in CR3. Three problems follow:

1. The kernel does not know which structures the firmware uses for paging. Those may sit in
   conventional memory, which the frame allocator treats as free. Boot-info v2 therefore marks
   boot-services memory as LOADER and does not reclaim it.
2. Nothing sets write-protection or no-execute on kernel memory, so kernel code and data are
   writable and the kernel can be overwritten through any bug that writes to the wrong address.
3. The spec (§5.2) requires virtual memory foundations before the scheduler (roadmap stage 4).

## Decision (proposed)

1. **Kernel owns CR3.** Bright Kernel builds a fresh PML4 from frames returned by the frame
   allocator, then loads CR3. Tables are allocated from usable memory and recorded in a table
   so they can be audited. The firmware tables are no longer used after the switch.
2. **Initial mapping.** Identity-map every normalized range: USABLE, LOADER, ACPI and RESERVED
   (for MMIO and firmware-visible data). Map with 2 MiB pages where aligned and 4 KiB pages
   elsewhere. Identity mapping keeps the physical addresses in boot-info v2 valid, so no
   pointer changes are needed in this stage.
3. **W^X for the kernel image.** The image at 2 MiB is split into text (read-only, executable),
   rodata (read-only, no-execute), and data (read-write, no-execute). The linker script will
   emit page-aligned section boundaries for this. Kernel stack pages are read-write, no-execute,
   with a guard page below.
4. **No-execute** requires `EFER.NXE`. The kernel sets it before switching tables and checks
   CPUID (`0x80000001` EDX bit 20) first. If NX is missing, the kernel panics. It does not
   silently run without W^X.
5. **Boot-services reclaim** becomes possible only after step 1 completes. Reclaim is a
   separate decision, recorded in a follow-up ADR, because it changes what the frame
   allocator can hand out at boot.
6. **Page-table ownership check**: after the switch, the kernel walks its own tables and
   verifies that frames it allocated for tables are not marked free in the frame allocator.

## Test plan (spec §19)

- Host unit tests for the table builder: mapping a range produces the expected entries,
  huge-page selection on aligned ranges, W^X bits set per section, and refusing to map a
  frame that is not usable or loader memory when asked to create a writable mapping.
- QEMU boot test: the kernel reports "paging: kernel tables active", reads and writes one
  usable frame through the new mapping, and verifies that a write to the kernel text page
  faults. The fault test needs an exception handler, which is in scope for this ADR as a
  minimal IDT handler that reports the fault address and halts.
- Run at 256 MiB and 2 GiB, as for stage 3.

## Consequences

- Any code that writes page-table entries becomes a security-sensitive path. It needs review.
- The minimal exception handler is required by the test plan. It is not an interrupt
  subsystem: no IRQs, no timer, no drivers.
- Identity mapping is kept for this stage. A higher-half kernel is a later ADR.

## Open questions for review

- Is identity mapping acceptable for stage 3 completion, or should the higher-half move be
  included now?
- Should table allocation use the frame allocator directly, or a reserved pool carved out at
  boot?
- Which fault reports are required before the scheduler (stage 4)?
