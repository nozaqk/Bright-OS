# ADR 0002: Physical memory management (roadmap stage 3)

- Status: Proposed — requires human review before any implementation (spec §19.3, §20.2)
- Date: 2026-12-08
- Depends on: ADR 0001 (toolchain), `docs/interfaces/boot-info-v1.md`
- Scope: physical page allocation only. Virtual memory, paging policy beyond identity mapping,
  swap and the heap allocator are separate decisions.

## Context

Roadmap stage 3 (spec §21) asks for "physical and virtual memory foundations with tests". The
spec (§5.2) requires specifying physical page allocation, allocation failure behaviour and memory
pressure handling.

Bright Kernel 0.0.1 cannot start this work. Boot-info layout 1 reports only three totals
(`mem_total_bytes`, `mem_usable_bytes`, `mem_map_entries`). It does not say which physical ranges
are usable, so the kernel has no source for an allocator. The firmware map is available in Bright
Boot before `ExitBootServices`, so the gap can be closed at the loader.

## Decision (proposed)

1. **Boot-info layout 2** adds a physical memory map to the contract, as an array of
   `{ base, length, type }` records with `type` in {usable, reserved, acpi-reclaim, acpi-nvs,
   bad, loader, kernel}. Layout 1 is kept, and the kernel rejects layouts it does not implement.
   The array is placed in loader-owned memory, and the pointer and count are added to the
   structure. A new `docs/interfaces/boot-info-v2.md` will specify it before code is written.
2. **Ranges are normalized by the loader**: sorted, page-aligned inward, overlapping ranges merged,
   and anything below 1 MiB marked reserved. The kernel does not rely on firmware ordering.
3. **Allocator**: a bitmap over 4 KiB frames, sized from the normalized map. The bitmap is placed in
   the first usable range large enough to hold it and marked as used. The bitmap is chosen over a
   buddy allocator for 0.0.1 of this stage because it is small, simple to test exhaustively, and
   has no fragmentation logic to get wrong. A buddy or per-CPU design can replace it behind the same
   interface if measurement requires it.
4. **Interface**: `pmm_alloc_frame()`, `pmm_free_frame(paddr)`, `pmm_stats()`. Frame ownership
   is tracked; double free and free of a reserved frame call `kpanic`. Allocation failure returns
   an explicit error. It is not silent and does not panic, so callers decide.
5. **Memory budget**: the 2 GB minimum target (spec §3) must be measured, not assumed. Stage 3
   acceptance includes a QEMU run at 2 GB and a documented bitmap overhead.

## Test plan (spec §19)

- Host unit tests for the allocator and range normalization, built with the host compiler and
  not linked into the kernel: exhaustion, free and reuse, double free, reserved-frame free.
- QEMU boot test extended with a memory summary and allocate/free checks at 256 MiB and 2 GB.
- Fault injection: a map with overlapping, unaligned and empty ranges must still boot and produce
  a normalized map.

## Consequences

- Boot-info v2 is a breaking change to the loader/kernel contract. Layout 1 remains documented for
  history, and both sides must be updated in one PR.
- Virtual memory is not decided here. Paging for stage 3 will be proposed separately, with its own
  ADR (CR3, page-table ownership, kernel mapping policy).
- No code is included in this ADR. It is a proposal for review.

## Open questions for review

- Is a frame bitmap acceptable for the 2 GB target, given its overhead (about 32 KiB per GiB at 4 KiB
  frames)?
- Should the kernel panic on bad boot-info v2 records, or drop the bad records and report them?
- Should reserved and firmware-reclaim memory be reported separately in `pmm_stats()`?
