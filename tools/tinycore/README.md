# Tiny Core base (milestone 1)

Remasters a Tiny Core Linux ISO into a Bright OS base image. Tiny Core is
independent of Debian and uses BusyBox and its own init.

## Files

- `remaster.sh <core.iso> <out.iso> [overlay-dir]`: unpacks the core
  initramfs, applies the overlay, repacks it, and rebuilds the ISO with the
  same isolinux boot layout.
- `overlay/`: files copied over the Tiny Core root filesystem. Currently only
  `etc/bright-release`.
- `tests/test-remaster.sh`: offline test. Builds a fake Tiny Core-shaped ISO
  (placeholder boot files, not bootable), remasters it, and checks the layout
  and overlay. Needs no network.

## Not done yet

- The real Tiny Core ISO is not fetched by these scripts. The sandbox proxy
  blocks tinycorelinux hosts, so the ISO must be supplied by path.
- No boot test yet. A remastered ISO is not claimed to boot until it has been
  booted in QEMU or VirtualBox.
- No Bright services, extensions or RAM measurements yet.
