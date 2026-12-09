# ADR 0010: Native executables, the user-space runtime and first tools

Status: Proposed (drafted for milestone 0.0.10, roadmap stage 10). Pending review.

## Context

Stage 10 requires native executable loading, a user-space runtime and useful system
tools. Until now, every user program was compiled into the kernel as a test blob, and
user processes could not reach the filesystem. The kernel also has no keyboard or
serial input path, so there is no interactive command line.

## Decision

1. **Executable format BRX1.** A 16-byte header (magic `BRX1`, entry offset, image
   length, four reserved zero bytes), then a flat, position-dependent image of at most
   one page. The loader rejects files with a bad magic, non-zero reserved bytes, a
   length that does not match the header, or an entry offset outside the image.
   BRX1 is deliberately not ELF: one segment, one page, no relocation.
2. **Loading.** `user_exec(name, arg)` reads the file from the volume (ADR 0008), parses
   it, and creates a process whose code page holds the image. The process starts at
   its entry offset.
3. **Argument passing.** Each process's stack page holds a NUL-terminated argument
   string at its top (up to 255 bytes). The address of that string is stored 8 bytes
   below it, and the initial stack pointer points at that address. A program reads its
   argument as `0(%rsp)`. No argv array, environment or auxiliary vector.
4. **Filesystem system calls (ABI v1 extension).**
   - `SYS_FS_LIST` (5): `rdi` = directory index, `rsi` = buffer, `rdx` = capacity.
     Returns the length of one `NAME SIZE` line, `0` past the last entry, or `-errno`.
     One line per call, so a listing never needs a large buffer.
   - `SYS_FS_READ` (6): `rdi` = NUL-terminated name, `rsi` = offset, `rdx` = buffer,
     `r10` = length (at most 256). Returns bytes read (`0` at end of file) or `-errno`.
   Both copy user memory only after checking that it lies inside the caller's window.
5. **Tools.** `echo` prints its argument. `ls` lists the volume. `cat NAME` prints a
   file. The tools are assembled from `user/*.S` and embedded in the kernel image.
   At boot, `tools_install` writes them to the volume as BRX1 files, replacing older
   copies. Commands then run from disk through `user_exec`, and the boot test waits for
   each to exit.
6. **Limits raised for this stage.** Process slots rise from 12 to 32, and scheduler
   threads from 16 to 32.

## Consequences

- Programs are now separate files on the volume, and the kernel no longer needs to
  embed each one. A host packaging tool comes with stage 11; until then the kernel
  generates the BRX1 header for its own tools.
- The "CLI" is a fixed command list run by the boot path. There is no interactive
  shell, because the kernel reads no input. This is stated plainly in the README.
- Single-page images and a flat address space limit how large a program can be.

## Security implications

- The loader and the system calls treat both the file and the caller as untrusted.
  Entry offsets and lengths are checked before any copy, and user pointers are
  validated against the caller's window byte by byte when they are read as names.
- A program can read any file on the volume. There is no permission model yet; that
  belongs to the security platform (stage 16).
- Argument strings are copied by the kernel into a fixed slot, so an oversized
  argument is rejected rather than truncated silently.
- Tools run in ring 3 with the same limits as any user program. They cannot write to
  the volume, because no write system call exists.

## Open questions

1. Interactive input (keyboard or serial receive) and a real shell.
2. Path names, directories and permissions.
3. Multi-page images, relocation and shared libraries.
4. Exit status reporting through a wait call (currently the boot path only checks
   that the process exits).
5. Reclaiming process memory after exit; slots are still never reused.

## Validation plan

- Host unit tests: BRX1 build and parse round trip, every rejection case (magic,
  reserved bytes, length mismatch, entry outside image, empty image, oversize image),
  and the listing line format including its size limit.
- QEMU boot test: installs three tools, then `echo` prints its argument, `ls` lists
  the known files, `cat alpha` prints the committed contents, `cat missing` reports
  an error with a non-zero exit status, and an unknown tool name is refused.
