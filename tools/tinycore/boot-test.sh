#!/usr/bin/env bash
# Boot a remastered Tiny Core ISO in QEMU and wait for the Bright marker.
#
# Usage: boot-test.sh <base.iso> <mem-mb> [timeout-seconds]
# Exit 0 when BRIGHT_OS_BOOT_OK appears on the serial console, 1 otherwise.
# The kernel and initramfs are taken from the ISO and booted directly, the
# same way the Debian Lite test does, because GRUB does not run under QEMU here.
set -euo pipefail

ISO="${1:?usage: $0 <base.iso> <mem-mb> [timeout]}"
MEM="${2:?memory in MB}"
TIMEOUT="${3:-600}"
MARKER="${BOOT_MARKER:-BRIGHT_OS_BOOT_OK}"
FAIL_MARKER="${BOOT_FAIL_MARKER:-}"

for tool in xorriso qemu-system-x86_64; do
  command -v "$tool" >/dev/null 2>&1 || { echo "missing tool: $tool" >&2; exit 1; }
done

WORK="$(mktemp -d "${TMPDIR:-/tmp}/bright-tc-boot.XXXXXX")"
SERIAL="$WORK/serial.log"
trap 'kill "${QPID:-0}" 2>/dev/null || true; rm -rf "$WORK"' EXIT

xorriso -osirrox on -indev "$ISO" -extract /boot/vmlinuz64 "$WORK/vmlinuz64" >/dev/null 2>&1 \
  || { echo "could not extract boot/vmlinuz64" >&2; exit 1; }

CORE=""
for name in corepure64.gz core.gz tinycore.gz corepure.gz; do
  if xorriso -osirrox on -indev "$ISO" -extract "/boot/$name" "$WORK/$name" >/dev/null 2>&1; then
    CORE="$WORK/$name"
    break
  fi
done
[ -n "$CORE" ] || { echo "no core initramfs in $ISO" >&2; exit 1; }

ACCEL=tcg
[ -w /dev/kvm ] && ACCEL=kvm
echo "booting $ISO with ${MEM} MB RAM (accel=$ACCEL, timeout ${TIMEOUT}s)"

qemu-system-x86_64 -machine "q35,accel=$ACCEL" -m "$MEM" -smp 2 \
  -kernel "$WORK/vmlinuz64" -initrd "$CORE" \
  -append "console=ttyS0,115200 console=tty0" \
  -display none -serial "file:$SERIAL" \
  -no-reboot -netdev user,id=n0 -device e1000,netdev=n0 &
QPID=$!

RESULT="timeout"
for _ in $(seq 1 "$TIMEOUT"); do
  sleep 1
  if grep -q "$MARKER" "$SERIAL" 2>/dev/null; then RESULT="booted"; break; fi
  if grep -q "Kernel panic" "$SERIAL" 2>/dev/null; then RESULT="kernel-panic"; break; fi
  if [ -n "$FAIL_MARKER" ] && grep -q "$FAIL_MARKER" "$SERIAL" 2>/dev/null; then RESULT="marker-failed"; break; fi
  kill -0 "$QPID" 2>/dev/null || { RESULT="qemu-exited"; break; }
done

kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true

echo "result: $RESULT at ${MEM} MB"
echo "--- serial log (last 40 lines) ---"
tail -n 40 "$SERIAL" 2>/dev/null || true

[ "$RESULT" = "booted" ]
