#!/usr/bin/env bash
# Assemble the overlay for the GTK image: base overlay, extensions, and the
# Bright Android Python package. Prints the staging directory.
#
# Usage: stage.sh <repo-root> <staging-dir> <tcz-base-url>
set -euo pipefail

REPO="${1:?repo root}"
STAGE="${2:?staging directory}"
TCZ="${3:?tcz base url}"
HERE="$(cd "$(dirname "$0")" && pwd)"

rm -rf "$STAGE"
mkdir -p "$STAGE"
cp -a "$HERE/overlay"/. "$STAGE"/

bash "$HERE/install-extensions.sh" "$TCZ" "$HERE/extensions/packages.txt" "$STAGE" >&2

mkdir -p "$STAGE/opt/bright-android"
cp -a "$REPO/bright_android" "$STAGE/opt/bright-android/"
rm -rf "$STAGE/opt/bright-android/bright_android/tests"
find "$STAGE/opt/bright-android" -name __pycache__ -type d -prune -exec rm -rf {} +

echo "$STAGE"
