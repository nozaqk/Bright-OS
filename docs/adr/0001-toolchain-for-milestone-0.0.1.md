# ADR 0001: Toolchain for milestone 0.0.1 (UEFI kernel bring-up proof)

- Status: Proposed — awaiting human review (spec §19.3, §20.2: architectural decisions need review)
- Date: 2026-12-08
- Scope: milestone 0.0.1 only (spec §21.1). Not a decision for the whole kernel.

## Context

The spec (§4.1) prefers Rust for memory-safe kernel and system components where feasible, and
asks that a language or toolchain be documented before it is committed to (§4.1, §22).

The build environment for this milestone is a sandbox with outbound HTTPS through a policy proxy.
Installing the Rust `x86_64-unknown-uefi` and `x86_64-unknown-none` targets failed: the proxy
refuses the tunnel to `static.rust-lang.org` with HTTP 403 (CONNECT tunnel failed, response 403).
This is a policy block, not a transient failure, and it was not worked around.

Available through the distribution package archive: gcc, clang, lld, nasm, binutils, gnu-efi 3.0.15,
mtools, QEMU (system x86-64) and OVMF firmware.

## Decision

For milestone 0.0.1 only:

- Bright Boot is a UEFI application written in C against gnu-efi, built with gcc and linked with the
  gnu-efi startup object and linker script.
- The Bright Kernel is freestanding C plus one x86-64 assembly entry file, built with gcc and linked
  with a dedicated linker script at 2 MiB.
- No libc and no host runtime are linked into either target image.
- The test is a QEMU + OVMF boot with serial-log checks (tests/qemu/run.sh).

## Rationale

- Meets milestone 0.0.1 acceptance criteria (§21.1) with the tools that can actually be obtained here.
- C is explicitly allowed by §4.1 "where hardware, compiler, ABI or third-party integration
  requirements justify it, with explicit safety boundaries". Here the justification is the reachable
  toolchain. The explicit safety boundaries are: no dynamic allocation in the kernel, no `.bss`
  (enforced by a linker ASSERT), and a versioned, validated boot-information contract.
- The choice is small and cheap to revisit.

## Consequences

- Rust remains the preferred language for later kernel subsystems. Revisiting this ADR is required
  before any subsystem beyond 0.0.1 is written, when the Rust targets can be installed or vendored
  through an approved channel.
- Memory-safety guarantees of Rust are not available for 0.0.1 code. The code is small (about 150
  lines of C in the kernel), reviewed by a human, and has no allocation.
- Host build tools (gcc, gnu-efi, mtools, QEMU, OVMF) are development dependencies only and do not
  become target OS dependencies (spec §2, §20.1).

## Alternatives considered

- Rust with `x86_64-unknown-uefi`: preferred, blocked by the proxy in this environment.
- Rust with `x86_64-unknown-none` and a custom boot stub: same blocker.
- Assembly only: rejected, too error-prone for the boot-information contract.
- Any Linux-based UEFI environment or a Linux kernel as the loader: excluded by spec §2.

## Open items

- Human review and approval of this ADR.
- Integrity validation of the kernel image (spec §4.3): not implemented in 0.0.1; an open decision.
- Secure Boot: not supported (spec §4.3).
