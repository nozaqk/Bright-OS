# ADR 0005: Processes and the initial system interface

Status: Proposed (drafted for milestone 0.0.5, roadmap stage 5). Pending review.

## Context

Bright Kernel 0.0.4 runs only kernel-mode threads (ADR 0004). Roadmap stage 5 requires
a user/kernel boundary, a process model and an initial system-call contract. Open
decisions 3 (kernel ABI and system calls) and 6 (scheduler and process model) in
README section 22 must be decided before user code depends on them.

## Decision

1. **Process model (0.0.5).** A process is one user-mode thread plus a user mapping,
   created from a built-in image. It runs in the same page tables as the kernel.
   The user address range is separate from the identity map. Kernel pages are not
   marked user, so ring-3 code cannot touch them.
2. **User address layout.** Each process gets a 64 KiB slot at
   `0x0000_4000_0000_0000 + slot * 0x10000`. The first 4 KiB page is code (read and
   execute, user). The second is stack (read and write, no execute, user). The stack
   grows down from the end of that page.
3. **System-call mechanism.** `int 0x80` through an interrupt gate with DPL 3. The
   kernel entry is the same frame path used for interrupts (ADR 0004). The TSS
   `rsp0` is set to the thread's kernel stack on every switch, so the CPU enters the
   kernel on the right stack. `SYSCALL`/`SYSRET` is deferred.
4. **Calling convention.** `rax` holds the call number. `rdi`, `rsi` and `rdx` hold
   arguments. The result comes back in `rax`. Failures are negative errno values.
5. **Initial calls (v1).** `SYS_WRITE` (1) writes up to 256 bytes from the caller's
   code page to the serial port. `SYS_EXIT` (2) ends the process with a status code.
   Unknown numbers return `-ENOSYS`. See `docs/interfaces/syscall-v1.md`.
6. **Argument validation.** The kernel checks that every user pointer and length lies
   inside the caller's own mapped page before it reads memory. A bad range returns
   `-EFAULT`. The kernel never trusts a user pointer that is not range-checked.
7. **Faults from ring 3.** A page fault or other exception raised in user mode ends
   that process and logs the vector, rip and cr2. The kernel keeps running. A fault in
   kernel mode is still fatal.
8. **Exception frame.** Exceptions now push the same 15 general-purpose registers as
   interrupts, so one frame layout serves both. A fault handler may return the frame
   of another thread, which is how a faulting process is switched out.

## Consequences

- The kernel gains ring-3 segments, a TSS and a DPL-3 gate. `gdt.c` owns them.
- Paging gains a user bit. Intermediate tables on a user path also carry it.
- The initial system interface is small and testable. It is not a stable ABI.
  `syscall-v1` may change before 0.1 with an ADR.

## Security implications

- One shared address space means user code could in principle read kernel memory if
  it were mapped user. The kernel maps only the user slots with the user bit, and a
  test checks that a user write to kernel text faults.
- User pointers are validated by range before use. Overflow in range arithmetic is
  rejected.
- No credentials, no file access and no device access are exposed by v1.

## Open questions

1. Per-process page tables (separate CR3 values). Needed for real isolation between
   processes. Deferred: it changes the kernel mapping lifecycle.
2. `SYSCALL`/`SYSRET` for a faster entry. Deferred until there is a measured need.
3. Whether the user slot size and base should be fixed or configurable.
4. Thread creation from user space and wait/reap semantics. Deferred to a later
   stage; v1 has no fork or wait.

## Validation plan

- Host unit tests for user pointer range checks and paging user-bit propagation.
- QEMU boot test (256 MiB and 2 GiB) that runs a ring-3 program which writes through
  `SYS_WRITE` and exits with `SYS_EXIT`, and a second ring-3 program that writes to
  kernel text and must be killed by a page fault.
