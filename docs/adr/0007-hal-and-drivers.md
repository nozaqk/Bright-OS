# ADR 0007: Hardware abstraction, device discovery and the first drivers

Status: Proposed (drafted for milestone 0.0.7, roadmap stage 7). Pending review.

## Context

Stage 7 requires device discovery and initial drivers. Open decision 4 (monolithic
kernel module boundary and driver isolation) must be recorded. The kernel so far
talks directly to the LAPIC, PIT, PICs and serial port. There is no device model,
no PCI enumeration and no DMA path.

## Decision

1. **Discovery: PCI configuration space, mechanism 1.** Bus 0 is scanned through
   the legacy ports `0xCF8` (address) and `0xCFC` (data). A device is recorded for
   each present function. Header type 0 BARs and the interrupt line are read.
   ECAM (memory-mapped configuration, from ACPI MCFG) and buses other than 0 are
   deferred. The scan is bounded at 16 devices.
2. **Driver model: compiled in, matched by vendor and device ID.** A static table in
   `hal.c` lists drivers with a probe function. `hal_probe_pci` calls probe for each
   matching device, and a driver binds at most once. This is monolithic: drivers run
   in kernel mode with full access. Isolation is not provided in this stage.
3. **HAL surface (0.0.7).** Port I/O helpers (`ioport.h`), PCI access (`pci.h`), the
   driver table (`hal.h`), and DMA memory from the frame allocator. DMA buffers are
   allocated as physically contiguous frames and reached through the identity map.
4. **First driver: virtio-rng, legacy transport, polling.** The transitional virtio
   random-number device (vendor `0x1AF4`, device `0x1005`) is driven over its
   legacy I/O-port register block (BAR 0). The driver resets the device, negotiates
   no optional features, sets up one virtqueue, and reads entropy with a
   device-writable descriptor. It polls the used ring. No interrupts are used.
5. **Virtqueue layout (legacy).** Descriptor table, then the available ring, then
   the used ring aligned to 4 KiB, all in one contiguous allocation. The queue
   address is written as a page frame number. The layout is computed in pure code
   (`virtio_core.c`) and unit-tested.

## Consequences

- The kernel can enumerate devices and bind a driver to one. The result is logged.
- Drivers must allocate DMA memory from the frame allocator. A driver cannot use
  memory it has not been given.
- Polling makes the driver simple but wastes CPU while waiting. Interrupts will be
  added with MSI or the legacy line in a later stage.
- Bus 0 only means devices behind bridges are not found yet.

## Security implications

- A device controls the bytes it writes into the DMA buffer. The driver copies out
  at most the length the device reports and no more than was requested.
- Legacy virtio has no IOMMU protection here. A malicious device could write
  anywhere in memory it can address. Acceptable for QEMU; an IOMMU is needed before
  any real hardware is trusted. This is recorded as a gap, not a claim of safety.
- Port I/O is available only to ring 0. User processes cannot reach devices.

## Open questions

1. ECAM and buses beyond 0; PCI-to-PCI bridge traversal.
2. Interrupt delivery for devices (INTx routing via the IOAPIC, or MSI/MSI-X).
3. Modern virtio transport (PCI capabilities, MMIO BARs).
4. Driver isolation: user-space drivers with capability-restricted DMA and an IOMMU.
5. Hot plug and device removal.

## Validation plan

- Host unit tests: PCI configuration address encoding, BAR decoding and the
  virtqueue layout for several queue sizes, including invalid sizes.
- QEMU boot test with `-device virtio-rng-pci`: the driver binds, the device yields
  32 bytes twice, and the two reads differ and are not all zero.
