#!/usr/bin/env bash
# Audit which Bright OS components exist as Tiny Core extensions (.tcz).
#
# Usage: audit-extensions.sh <tcz-directory-url> [report-file]
# The directory URL is an index of the extension repo, for example
#   https://tinycorelinux.mirrorservice.org/17.x/x86_64/tcz/
# The script fetches the listing, matches each required component, and writes a
# report. It exits 0 even when components are missing: missing is the result to
# act on, not a test failure.
set -euo pipefail

BASE="${1:?usage: $0 <tcz-directory-url> [report-file]}"
REPORT="${2:-}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/bright-tcz.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

LISTING="$WORK/listing.html"
curl -fsSL --retry 2 -o "$LISTING" "$BASE"

# Pull the .tcz file names out of the HTML index.
grep -oE 'href="[^"]+\.tcz"' "$LISTING" | sed -E 's/^href="//; s/"$//' | sed 's#.*/##' | sort -u > "$WORK/names.txt"
TOTAL="$(wc -l < "$WORK/names.txt" | tr -d ' ')"

# Components Bright OS needs, as grep patterns over the extension names.
# Each line: label|pattern
COMPONENTS='python3|^python3[.-]?[0-9]*\.tcz$
dbus|^dbus[^/]*\.tcz$
polkit|^polkit[^/]*\.tcz$
glib2|^glib2[^/]*\.tcz$
gtk3|^gtk3[^/]*\.tcz$
wayland|^wayland[^/]*\.tcz$
alsa|^alsa[^/]*\.tcz$
udev|^(eudev|udev)[^/]*\.tcz$
bluez|^bluez[^/]*\.tcz$
wifi-wpa|^wpa[_-]?supplicant[^/]*\.tcz$
dbus-python3.14|^dbus-python3\.14\.tcz$
pygobject|^py.*gobject[^/]*\.tcz$|^pygobject[^/]*\.tcz$
gobject-introspection|^gobject-introspection[^/]*\.tcz$
polkit-gir|^polkit-gir\.tcz$
pyqt6|^(pyqt|PyQt)[^/]*\.tcz$
networkmanager|^(networkmanager|NetworkManager)[^/]*\.tcz$
flatpak|^flatpak[^/]*\.tcz$'

{
  echo "# Tiny Core extension audit"
  echo
  echo "Source: $BASE"
  echo "Extensions in index: $TOTAL"
  echo
  echo "| Component | Found | Matching extensions |"
  echo "|---|---|---|"
  while IFS='|' read -r label pattern; do
    [ -n "$label" ] || continue
    matches="$(grep -E "$pattern" "$WORK/names.txt" | tr '\n' ' ' | sed 's/ $//' || true)"
    if [ -n "$matches" ]; then found="yes"; else found="**no**"; matches="-"; fi
    echo "| $label | $found | $matches |"
  done <<< "$COMPONENTS"
} > "$WORK/report.md"

cat "$WORK/report.md"
if [ -n "$REPORT" ]; then cp "$WORK/report.md" "$REPORT"; fi
