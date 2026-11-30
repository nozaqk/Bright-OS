#!/usr/bin/env bash
# Install the Bright OS dashboard into /opt/bright-dashboard and start it.
#
# systemd systems: installs and enables bright-status and bright-dashboard.
# Tiny Core (no systemd): appends the start commands to /opt/bootlocal.sh.
# Run as root.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
DEST=/opt/bright-dashboard

[ "$(id -u)" -eq 0 ] || { echo "run as root" >&2; exit 1; }

mkdir -p "$DEST"
install -m 0644 "$HERE/dashboard.html" "$DEST/dashboard.html"
install -m 0755 "$HERE/status.py" "$DEST/status.py"

if command -v systemctl >/dev/null 2>&1 && [ -d /run/systemd/system ]; then
  install -m 0644 "$HERE/bright-status.service" /etc/systemd/system/bright-status.service
  install -m 0644 "$HERE/bright-dashboard.service" /etc/systemd/system/bright-dashboard.service
  systemctl daemon-reload
  systemctl enable --now bright-status.service bright-dashboard.service
  echo "installed with systemd: http://127.0.0.1:8765/dashboard.html"
else
  BOOT=/opt/bootlocal.sh
  MARK="# bright-dashboard"
  if ! grep -qF "$MARK" "$BOOT" 2>/dev/null; then
    cat >> "$BOOT" <<EOT
$MARK
(/usr/bin/python3 $DEST/status.py $DEST/status.json >/dev/null 2>&1 &)
(cd $DEST && /usr/bin/python3 -m http.server 8765 --bind 127.0.0.1 >/dev/null 2>&1 &)
EOT
  fi
  (/usr/bin/python3 "$DEST/status.py" "$DEST/status.json" >/dev/null 2>&1 &)
  (cd "$DEST" && /usr/bin/python3 -m http.server 8765 --bind 127.0.0.1 >/dev/null 2>&1 &)
  echo "installed for Tiny Core: http://127.0.0.1:8765/dashboard.html"
fi
