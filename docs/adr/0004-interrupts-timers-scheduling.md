# ADR 0004: Interrupts, timers and first scheduled execution contexts (roadmap stage 4)

- Status: Proposed. Requires human review before any implementation (spec §19.3, §20.2).
- Date: 2026-12-09
- Depends on: ADR 0002 (physical memory), ADR 0003 (kernel page tables and W^X). Both are pending review, so this ADR is also pending.
- Scope: local APIC, interrupt routing, one timer, round-robin kernel threads with preemption.
  Not included: user mode, system calls, process isolation, SMP (one CPU only), power management.

## Context

Bright Kernel 0.0.3 handles CPU exceptions only. It has no external interrupts, no timer, and
runs a single flow of control. The spec's stage 4 outcome is "interrupt handling and first
scheduled execution contexts". Stage 5 (user/kernel boundary) depends on this.

Facts from the current state:
- The IDT installed in 0.0.3 covers vectors 0..31 only.
- Interrupts are masked (`cli` is set on entry from Bright Boot).
- Serial output is polled and needs no interrupts.
- Paging is kernel-owned and W^X, so new stacks and code can be placed and protected.

## Decision (proposed)

1. **Interrupt controller: local APIC only.** Disable the legacy 8259 PIC by masking all of its
   lines, then enable the LAPIC through `IA32_APIC_BASE`. The LAPIC MMIO page is mapped as RW NX
   with cache-disable (PCD|PWT), which requires a new page-table flag helper. The APIC is
   reached through the identity map, so its address must appear in the memory map as RESERVED
   (the 0.0.2 normalizer already reports firmware MMIO that way; this must be checked at boot).
2. **Timer: LAPIC timer in periodic mode**, calibrated once against the PIT channel 2 gate
   (QEMU and common PC hardware provide it). Tick rate 100 Hz. Calibration failure is a panic.
   HPET and TSC-deadline are deferred: they add firmware-table parsing that is not needed yet.
3. **Interrupt entry**: vectors 32 and up get stubs in the same style as `kernel/exceptions.S`.
   Each stub saves all general-purpose registers into a frame, then calls one C dispatcher. The
   dispatcher sends EOI for LAPIC vectors. Spurious vector 0xFF is handled with no EOI.
4. **Scheduler: round-robin over kernel threads.** Each thread has its own 16 KiB stack from
   the frame allocator (guard page below, unmapped; enforced by the page tables from ADR 0003).
   Preemption happens only on the timer interrupt. No priorities in this stage.
5. **Context switch**: save callee-saved registers, RSP and RFLAGS of the outgoing thread; load
   those of the incoming thread. The interrupt frame is the same layout on both sides, so a
   switch from inside the timer handler reuses the normal return path.
6. **Blocking and sleeping**: `sleep_ticks(n)` and a `yield()`. No mutexes beyond disabling
   interrupts around scheduler state. Locking across CPUs is out of scope.
7. **Interrupt state is explicit**: the kernel never runs with IF=1 inside the scheduler's own
   code. Enabling interrupts after `lidt` and LAPIC init is the last step of boot before the
   first thread starts.

## Test plan (spec §19)

- Host unit tests for the scheduler's run queue and sleep bookkeeping: round-robin order, sleep
  expiry, removal of a finished thread, empty-queue behaviour. The context-switch assembly is
  not host-testable and is covered by QEMU only.
- QEMU boot test:
  - the LAPIC is enabled and the timer calibrates within a stated tolerance (e.g. 90..110 Hz
    tick count over 100 ms of PIT time);
  - two kernel threads each print a counter; both counters must advance and the output must
    interleave;
  - a sleeping thread wakes after its tick count, within one tick of the target;
  - a stack-guard write faults and is reported by the exception handler, as the paging test
    does for text.
- Run at 256 MiB and 2 GiB, as for earlier stages.
- Negative test: an unexpected external interrupt vector is reported and halts, rather than
  being silently ignored.

## Consequences

- Interrupt handling makes the kernel re-entrant in new ways. Any kernel data touched from a
  handler must be reviewed. The first version keeps handler work minimal: the timer only
  increments a tick count and requests a reschedule.
- LAPIC MMIO mapping needs cache-disable, which the paging code does not support yet. This
  adds a flag to the table builder.
- Stacks come from the frame allocator. Stack size is fixed at 16 KiB. Growing stacks are not
  supported.

## Open questions for review

- Is the PIT-calibrated LAPIC timer acceptable for the first version, or should the kernel
  require a known-frequency source first?
- Should the first version support thread exit and stack reclamation, or leave them to stage 5?
- Should the 16 KiB stack size be a tuning constant or fixed in this ADR?
