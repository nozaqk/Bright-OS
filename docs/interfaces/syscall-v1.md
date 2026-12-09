# Bright System Call Interface, version 1

Status: Proposed with ADR 0005. Milestone 0.0.5. Not a stable ABI.

## Entry

- Instruction: `int 0x80`. The gate is DPL 3, so user code may invoke it.
- Call number: `rax`.
- Arguments: `rdi`, `rsi`, `rdx`.
- Return value: `rax`. Negative values are errors (Linux-style numbers).
- All other registers are preserved except `rax`.

## Calls

| Number | Name | Arguments | Returns |
|---|---|---|---|
| 1 | `SYS_WRITE` | `rdi` = user pointer, `rsi` = length (0..256) | Bytes written, or `-EFAULT` (-14) if the range is not inside the caller's code page or the length is too large. |
| 2 | `SYS_EXIT` | `rdi` = exit status | Does not return. The process ends and the status is logged. |

Any other number returns `-ENOSYS` (-38).

## Validation rules

For `SYS_WRITE`, the range `[ptr, ptr + len)` must satisfy:

1. `len <= 256`.
2. `ptr` lies within the caller's code page.
3. `ptr + len` does not exceed the end of that page. Overflow is rejected.

## Faults

A fault in user mode terminates the calling process. The kernel logs
`process: killed by vector V at rip R, cr2 A` and continues with other threads.
