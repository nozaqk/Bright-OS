#!/usr/bin/env bash
# Build the Bright OS ISO from the archiso profile in build/archiso.
# Runs mkarchiso inside an Arch Linux container, so the host can be any Linux
# with Docker. Output: build/output/archiso/<iso>.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROFILE="${ROOT}/build/archiso"
OUT="${ROOT}/build/output/archiso"
WORK="${ROOT}/build/work/archiso"
IMAGE="${BRIGHT_ARCH_IMAGE:-archlinux:latest}"

command -v docker >/dev/null 2>&1 || { echo "docker is required" >&2; exit 1; }

mkdir -p "$OUT" "$WORK"

docker run --rm --privileged \
  -v "${PROFILE}:/profile:ro" \
  -v "${OUT}:/out" \
  -v "${WORK}:/work" \
  "$IMAGE" \
  bash -euxc '
    pacman -Sy --noconfirm --needed archiso
    mkarchiso -v -w /work -o /out /profile
  '

echo "ISO written to ${OUT}"
ls -lh "${OUT}"
