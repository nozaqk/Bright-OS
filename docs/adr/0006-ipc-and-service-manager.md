# ADR 0006: IPC and the service manager

Status: Proposed (drafted for milestone 0.0.6, roadmap stage 6). Pending review.

## Context

Stage 5 gave the kernel ring-3 processes and a system-call entry (ADR 0005). Stage 6
needs controlled local communication between processes, and supervised services.
Open decisions 7 (IPC mechanism and message schema) and 8 (service manager
architecture) in README section 22 must be decided first.

## Decision

1. **Endpoints are kernel objects.** The kernel owns a fixed table of endpoints
   (4 in 0.0.6). Each has a bounded queue of 4 messages, each at most 64 bytes.
2. **Capabilities are handles.** A process can use only the handles the kernel
   granted when it was created. Handle 0 and handle 1 are the only handles
   (`USER_HANDLES = 2`). A process cannot name an endpoint it was not granted, and it
   cannot forge a handle, because the table lives in the kernel.
3. **Messages are copied by the kernel.** The sender's buffer is validated against
   the sender's own mapped window. Copies use the shared address space. There is no
   shared memory between processes in this stage.
4. **Blocking receive, non-blocking send.**
   - `SYS_RECV` takes a message from the queue if one is present. Otherwise the
     thread blocks until a message arrives. A blocked receiver's destination buffer
     is recorded, so a sender can deliver directly into it without a queue slot.
   - `SYS_SEND` delivers directly to a waiting receiver, or queues the message. If
     the queue is full it returns `-EAGAIN`. Blocking send is deferred.
   - One waiting receiver per endpoint. A second receiver gets `-EBUSY`.
5. **Size rules.** A message larger than the receiver's buffer is refused with
   `-EMSGSIZE`. It is not truncated. The sender learns of the refusal, and the message
   stays queued for a later receive.
6. **Service manager (kernel side, 0.0.6).** A static table lists services: name,
   built-in program, granted handles, and restart limit. Services start at boot. When a
   service process exits:
   - status 0: the service is `DONE`.
   - non-zero status (including a fault, reported as 128 + vector): the service is
     restarted with the same program and handles, up to its restart limit, then
     marked `FAILED`.
   The manager logs each event on the serial port. Restart creates a new process
   in a new slot; the old slot's pages are not reclaimed in this stage.
7. **Service programs** are position-independent machine code assembled from
   `user/*.S` at build time and embedded in the kernel image as read-only blobs.

## Consequences

- The system-call numbers `SYS_SEND` (3) and `SYS_RECV` (4) are added to
  `docs/interfaces/syscall-v1.md`. The user window grows from the code page to the
  code page and the stack page, so a process can receive into its stack.
- Scheduler gains a `BLOCKED` state, which the selector skips until a waker
  sets the thread READY and writes its result into the saved frame.
- Service manager policy is fixed in the kernel. It is not configurable at run
  time and does not read a manifest.

## Security implications

- Endpoints are the only inter-process channel. Processes cannot read each other's
  memory (one shared address space still allows it in principle; see ADR 0005). This
  is a remaining gap, and per-process page tables are the fix.
- A process that spams a full queue only blocks itself (`-EAGAIN`). It cannot
  consume unbounded kernel memory.
- Handles are per process and fixed at creation. There is no handle transfer.

## Open questions

1. Blocking send with timeouts, and multi-receiver endpoints.
2. Handle transfer and capability revocation.
3. Reclaiming the memory of exited or restarted processes.
4. A service manifest format and run-time service control.

## Validation plan

- Host unit tests for the bounded queue (order, full, empty, size checks).
- QEMU boot test: a logger service receives a message from a client process
  and prints it; a flaky service is restarted to its limit and then marked failed.
