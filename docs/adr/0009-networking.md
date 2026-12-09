# ADR 0009: Network device and first protocol support

Status: Proposed (drafted for milestone 0.0.9, roadmap stage 9). Pending review.

## Context

Stage 9 requires an initial network-device driver and protocol support. The kernel has
a polled virtio transport (ADR 0007, ADR 0008) and a PCI driver table. It has no
network path. Stage 9 must prove that the kernel can send and receive Ethernet frames
on a real device model, and must keep the protocol logic testable on the host.

## Decision

1. **Driver: virtio-net, legacy transport, polled.** Vendor `0x1AF4`, device `0x1000`.
   Queue 0 is receive and queue 1 is transmit. Feature `VIRTIO_NET_F_MAC` (bit 5) is
   the only feature negotiated, so the MAC address is read from device config. No
   checksum offload, no mergeable buffers, no control queue. Because
   `VIRTIO_NET_F_MRG_RXBUF` is not negotiated, every frame carries a 10-byte
   `virtio_net_hdr` in front of it.
2. **Receive path.** Eight fixed 2 KiB device-writable buffers are posted at start-up,
   one per descriptor. Each poll of the used ring copies one frame out, checks its
   length against the buffer bounds, and reposts the buffer. Frames that are too long
   or too short are dropped and counted, never passed up.
3. **Transmit path.** One 2 KiB buffer and one descriptor. Each send waits for the
   device's used-ring completion before returning, so there is at most one frame in
   flight. Frames larger than 1514 bytes are rejected.
4. **Protocol layer: Ethernet and ARP only.** `net_core.c` builds ARP requests, parses
   Ethernet/IPv4 ARP frames with validation, and keeps a small ARP cache with
   round-robin eviction. All of it is pure and host-tested. The kernel learns the
   sender of every ARP frame it receives into the cache.
5. **Address configuration is static.** The local address is `10.0.2.15`, the
   default for QEMU user-mode networking. There is no DHCP. The test resolves the
   gateway `10.0.2.2` and prints its MAC address.
6. **Polling, no interrupts.** Interrupts stay masked until stage 10 needs them. The
   driver uses bounded spin loops, and resolution gives up after five attempts with
   a bounded number of polls each.

## Consequences

- The stage proves frame transmission and reception on a virtio device, and the
  ARP reply from the gateway proves the receive path end to end.
- Only the ARP path and gateway resolution are implemented. There is no IP send or
  receive, no ICMP, no TCP or UDP, and no socket interface. These belong to later
  work.
- The one-frame-in-flight transmit model is simple but slow. It is not a performance
  claim.

## Security implications

- The network is untrusted input. The receive path bounds-checks length before any
  copy, and the ARP parser rejects anything that is not Ethernet/IPv4 ARP with the
  expected field sizes. Frames are copied out of DMA memory into a local buffer
  before parsing.
- ARP is unauthenticated. The cache accepts any sender's claim about an address, so
  a spoofed reply can redirect the kernel's view of the gateway. This is accepted for
  this stage and is listed in the open questions.
- No packet is delivered to user space, so the stage adds no new user-visible
  attack surface.
- DMA buffers are kernel-owned and zeroed at allocation. The device is given only
  those buffers.

## Open questions

1. ARP authentication, cache expiry and request rate limiting.
2. Interrupt-driven receive and the IRQ path for virtio-net (MSI-X).
3. IPv4 and ICMP, then UDP and TCP.
4. Negotiating checksum offload and mergeable buffers.
5. Real hardware NICs. Only the virtio device model is supported.

## Validation plan

- Host unit tests: ARP request byte layout (broadcast destination, ethertype 0x0806,
  opcode, field sizes), reply parsing with rejection cases (short frame, wrong ethertype,
  wrong hardware or protocol type, unknown opcode), and ARP cache lookup, in-place update
  and round-robin eviction.
- QEMU boot test with `-netdev user,id=net0` and
  `-device virtio-net-pci,netdev=net0,vectors=0,disable-modern=on`. The gateway must
  answer ARP, and the boot log must show its MAC address.
