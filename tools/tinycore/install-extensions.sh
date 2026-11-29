#!/usr/bin/env bash
# Unpack Tiny Core extensions (.tcz) and their dependencies into a root tree.
#
# Usage: install-extensions.sh <tcz-base-url> <packages.txt> <dest-root>
# Each .tcz is a squashfs image of files rooted at /. Dependencies come from the
# matching .tcz.dep file and are installed too. Exits non-zero if an extension
# cannot be fetched, so a missing package fails the build instead of the boot.
set -euo pipefail

BASE="${1:?usage: $0 <tcz-base-url> <packages.txt> <dest-root>}"
LIST="${2:?packages list}"
DEST="${3:?destination root}"
command -v unsquashfs >/dev/null 2>&1 || { echo "missing tool: unsquashfs (squashfs-tools)" >&2; exit 1; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/bright-tcz-install.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$DEST"

declare -A seen=()
queue=()
while IFS= read -r line; do
  line="${line%%#*}"
  line="$(echo "$line" | xargs || true)"
  [ -n "$line" ] && queue+=("$line.tcz")
done < "$LIST"

while [ "${#queue[@]}" -gt 0 ]; do
  name="${queue[0]}"
  queue=("${queue[@]:1}")
  [ -n "${seen[$name]:-}" ] && continue
  seen[$name]=1

  curl -fsSL --retry 2 -o "$WORK/$name" "$BASE/$name" \
    || { echo "error: cannot fetch $name from $BASE" >&2; exit 1; }

  if curl -fsSL --retry 2 -o "$WORK/$name.dep" "$BASE/$name.dep" 2>/dev/null; then
    while IFS= read -r dep; do
      dep="${dep%%#*}"
      dep="$(echo "$dep" | xargs || true)"
      [ -n "$dep" ] && queue+=("$dep")
    done < "$WORK/$name.dep"
  fi

  unsquashfs -n -f -d "$DEST" "$WORK/$name" >/dev/null \
    || { echo "error: cannot unpack $name" >&2; exit 1; }
  echo "installed $name"
  rm -f "$WORK/$name"
done
