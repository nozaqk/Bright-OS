#!/bin/sh
# Boot-time import check for the GTK front end. Prints one line to the serial
# port (ttyS0) and the console:
#   BRIGHT_SELFTEST_OK ...      python, GTK, D-Bus and bright_android import
#   BRIGHT_SELFTEST_FAIL ...    anything else, with the error
say() {
  echo "$1" > /dev/ttyS0 2>/dev/null
  echo "$1" > /dev/console 2>/dev/null
}

say "BRIGHT_SELFTEST_START"
PY=/usr/local/bin/python3.14
[ -x "$PY" ] || PY="$(command -v python3.14 2>/dev/null || command -v python3 2>/dev/null)"
if [ -z "$PY" ]; then
  say "BRIGHT_SELFTEST_FAIL no python found"
  exit 0
fi

out="$(PYTHONPATH=/opt/bright-android timeout 300 "$PY" -c "
import gi
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk
import dbus
from bright_android import gtk_gui
print('python', __import__('sys').version.split()[0], 'gtk', gtk_gui.GTK_AVAILABLE)
" 2>&1)"
rc=$?
line="$(echo "$out" | tr '\n' ' ' | cut -c1-400)"
if [ "$rc" -eq 0 ]; then
  say "BRIGHT_SELFTEST_OK $line"
else
  say "BRIGHT_SELFTEST_FAIL rc=$rc $line"
fi
exit 0
