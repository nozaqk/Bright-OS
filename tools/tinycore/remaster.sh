#!/usr/bin/env bash
# Remaster a Tiny Core Linux ISO into a Bright OS base ISO.
#
# Usage: remaster.sh <core.iso> <out.iso> [overlay-dir]
#
# The overlay directory is copied over the unpacked core filesystem before
# repacking. Files there win over the originals. Default: tools/tinycore/overlay.
#
# This is milestone 1 of the Tiny Core base: it proves the ISO can be opened,
# changed and rebuilt. It does not yet add Bright services or extensions.
set -euo pipefail

# cpio must create the device nodes in the Core image, which needs root.
if [ "$(id -u)" -ne 0 ]; then
  command -v sudo >/dev/null 2>&1 || { echo "run as root or install sudo" >&2; exit 1; }
  exec sudo -E bash "$0" "$@"
fi

if [ "$#" -lt 2 ]; then
  echo "usage: $0 <core.iso> <out.iso> [overlay-dir]" >&2
  exit 2
fi

CORE_ISO="$1"
OUT_ISO="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
OVERLAY="${3:-$HERE/overlay}"
VOLID="${BRIGHT_VOLID:-BRIGHTTC}"

for tool in xorriso cpio gzip find; do
  command -v "$tool" >/dev/null 2>&1 || { echo "missing tool: $tool" >&2; exit 1; }
done
[ -f "$CORE_ISO" ] || { echo "core ISO not found: $CORE_ISO" >&2; exit 1; }
[ -d "$OVERLAY" ] || { echo "overlay directory not found: $OVERLAY" >&2; exit 1; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/bright-tc.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

# Run a command, keep its output, and show it if the command fails.
run() {
  local log="$WORK/last.log"
  if ! "$@" >"$log" 2>&1; then
    echo "error: command failed: $*" >&2
    cat "$log" >&2
    exit 1
  fi
}

ISO_TREE="$WORK/iso"
ROOTFS="$WORK/rootfs"
mkdir -p "$ISO_TREE" "$ROOTFS"

echo "==> unpacking $CORE_ISO"
run xorriso -osirrox on -indev "$CORE_ISO" -extract / "$ISO_TREE"
echo "    ISO contents:"; (cd "$ISO_TREE" && find . -maxdepth 3 | sed 's/^/      /' | head -n 40)

# Tiny Core names its initramfs differently between releases and editions.
CORE_GZ=""
for name in corepure64.gz core.gz tinycore.gz corepure.gz; do
  if [ -f "$ISO_TREE/boot/$name" ]; then
    CORE_GZ="boot/$name"
    break
  fi
done
[ -n "$CORE_GZ" ] || { echo "no core initramfs (boot/*.gz) found in $CORE_ISO" >&2; exit 1; }

[ -f "$ISO_TREE/boot/isolinux/isolinux.bin" ] || {
  echo "boot/isolinux/isolinux.bin missing; this ISO is not a Tiny Core layout" >&2
  exit 1
}

echo "==> unpacking $CORE_GZ"
(cd "$ROOTFS" && gzip -dc "$ISO_TREE/$CORE_GZ" | cpio -id --no-absolute-filenames --quiet) || { echo "error: could not unpack $CORE_GZ" >&2; exit 1; }

echo "==> applying overlay $OVERLAY"
cp -a "$OVERLAY"/. "$ROOTFS"/

echo "==> repacking initramfs"
NEW_GZ="$WORK/new-core.gz"
(cd "$ROOTFS" && find . -print0 | cpio --null -o -H newc --quiet | gzip -9 -n > "$NEW_GZ")
cp "$NEW_GZ" "$ISO_TREE/$CORE_GZ"

echo "==> building $OUT_ISO"
run xorriso -as mkisofs -r -J -l -V "$VOLID" \
  -b boot/isolinux/isolinux.bin -c boot/isolinux/boot.cat \
  -no-emul-boot -boot-load-size 4 -boot-info-table \
  -o "$OUT_ISO" "$ISO_TREE"

echo "==> done"
echo "    core initramfs: $(du -h "$NEW_GZ" | cut -f1)"
echo "    ISO:            $(du -h "$OUT_ISO" | cut -f1)  $OUT_ISO"
