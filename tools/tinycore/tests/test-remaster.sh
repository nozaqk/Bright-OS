#!/usr/bin/env bash
# Offline test for remaster.sh. Builds a fake Tiny Core-shaped ISO (the boot
# files are placeholders, so it is not bootable), remasters it, and checks that
# the overlay reached the new initramfs and the ISO keeps the Tiny Core layout.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REMASTER="$HERE/../remaster.sh"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/bright-tc-test.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

fail() { echo "FAIL: $*" >&2; exit 1; }

# Fake core: a small rootfs with one original file.
CORE_ROOT="$WORK/core-root"
mkdir -p "$CORE_ROOT/etc" "$CORE_ROOT/opt"
echo "tinycore-original" > "$CORE_ROOT/etc/issue"
(cd "$CORE_ROOT" && find . -print0 | cpio --null -o -H newc --quiet | gzip -9 -n > "$WORK/corepure64.gz")

# Fake ISO tree in Tiny Core layout.
SRC="$WORK/src"
mkdir -p "$SRC/boot/isolinux"
head -c 4096 /dev/zero > "$SRC/boot/isolinux/isolinux.bin"
echo "placeholder" > "$SRC/boot/isolinux/isolinux.cfg"
echo "placeholder" > "$SRC/boot/vmlinuz64"
cp "$WORK/corepure64.gz" "$SRC/boot/corepure64.gz"
xorriso -as mkisofs -r -J -l -V TCFAKE \
  -b boot/isolinux/isolinux.bin -c boot/isolinux/boot.cat \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  -o "$WORK/core.iso" "$SRC" >/dev/null 2>&1

# Overlay with a marker file and a startup hook.
OVERLAY="$WORK/overlay"
mkdir -p "$OVERLAY/etc" "$OVERLAY/opt"
echo "BRIGHT_OS_TEST=1" > "$OVERLAY/etc/bright-release"
echo "#!/bin/sh" > "$OVERLAY/opt/bootlocal.sh"

OUT="$WORK/out.iso"
"$REMASTER" "$WORK/core.iso" "$OUT" "$OVERLAY" >/dev/null || fail "remaster.sh exited non-zero"
[ -s "$OUT" ] || fail "output ISO missing or empty"

# The new ISO must still have the Tiny Core layout.
for path in boot/isolinux/isolinux.bin boot/corepure64.gz boot/vmlinuz64; do
  xorriso -indev "$OUT" -find "/$path" -type f 2>/dev/null | grep -q "$path" \
    || fail "ISO lost $path"
done

# Unpack the new initramfs and check the overlay and the original file.
EXTRACT="$WORK/extract"
mkdir -p "$EXTRACT"
xorriso -osirrox on -indev "$OUT" -extract /boot/corepure64.gz "$EXTRACT/core.gz" >/dev/null 2>&1
(cd "$EXTRACT" && gzip -dc core.gz | cpio -id --no-absolute-filenames --quiet)
grep -q "BRIGHT_OS_TEST=1" "$EXTRACT/etc/bright-release" || fail "overlay marker missing"
[ -f "$EXTRACT/opt/bootlocal.sh" ] || fail "overlay startup hook missing"
grep -q "tinycore-original" "$EXTRACT/etc/issue" || fail "original core file lost"

echo "PASS: remaster keeps the Tiny Core layout and applies the overlay"
