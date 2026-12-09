# Bright System Call Interface, version 1

Version 1 was extended in milestone 0.0.10 (ADR 0010) with calls 5 and 6 below. Existing calls are unchanged.

Status: Proposed with ADR 0005 and ADR 0006. Milestone 0.0.6. Not a stable ABI.

## Entry

- Instruction: `int 0x80`. The gate is DPL 3, so user code may invoke it.
- Call number: `rax`.
- Arguments: `rdi`, `rsi`, `rdx`.
- Return value: `rax`. Negative values are errors (Linux-style numbers).
- All other registers are preserved except `rax`.

## Calls

| Number | Name | Arguments | Returns |
|---|---|---|---|
| 1 | `SYS_WRITE` | `rdi` = pointer, `rsi` = length (0..256) | Bytes written, or `-EFAULT` if the range is outside the caller's window. |
| 2 | `SYS_EXIT` | `rdi` = exit status | Does not return. The process ends, the status is logged and its service (if any) is notified. |
| 3 | `SYS_SEND` | `rdi` = handle, `rsi` = pointer, `rdx` = length (0..64) | Length sent. `-EBADF` for a handle not granted, `-EFAULT` for a bad range, `-EAGAIN` if the endpoint queue is full, `-EMSGSIZE` if the receiver's buffer is too small. |
| 4 | `SYS_RECV` | `rdi` = handle, `rsi` = buffer pointer, `rdx` = buffer size (0..256) | Length received. Blocks until a message arrives. `-EBADF`, `-EFAULT`, `-EBUSY` (another receiver is waiting), or `-EMSGSIZE` (the message stays queued). |
| 5 | `SYS_FS_LIST` | `rdi` = directory index, `rsi` = buffer, `rdx` = capacity (at most 256) | Length of one `NAME SIZE\n` line written at the buffer, `0` past the last entry, or `-EINVAL` / `-EFAULT`. |
| 6 | `SYS_FS_READ` | `rdi` = NUL-terminated name (at most 15 bytes), `rsi` = offset, `rdx` = buffer, `r10` = length (at most 256) | Bytes read (`0` at end of file), `-ENOENT`, `-EIO`, `-EINVAL`, or `-EFAULT`. |

Any other number returns `-ENOSYS` (-38).

## User window

A pointer and length are valid if `[ptr, ptr + len)` lies inside the caller's
window: its code page followed by its stack page (8 KiB in total). The window
grew from the code page alone in 0.0.5 to include the stack in 0.0.6, so a
process can receive into its stack. Overflowing ranges are rejected. A length
over 256 is rejected.

## Handles

Each process has two handles, 0 and 1. The kernel grants them at creation time
(ADR 0006). A handle that was not granted, or one above 1, returns `-EBADF`.

## Faults

A fault in user mode terminates the calling process with status `128 + vector`.
The kernel logs `process: killed by vector V at rip R, cr2 A, error E` and
continues with other threads.
