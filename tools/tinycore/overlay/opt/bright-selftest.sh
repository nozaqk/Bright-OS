#!/bin/sh
# Boot-time import check for the GTK front end. Prints one line on the console:
#   BRIGHT_SELFTEST_OK ...      python, GTK, D-Bus and bright_android import
#   BRIGHT_SELFTEST_FAIL ...    anything else, with the error
PY=/usr/local/bin/python3.14
[ -x "$PY" ] || PY="$(command -v python3.14 2>/dev/null || command -v python3 2>/dev/null)"
if [ -z "$PY" ]; then
  echo "BRIGHT_SELFTEST_FAIL no python found" > /dev/console 2>/dev/null
  exit 0
fi

out="$(PYTHONPATH=/opt/bright-android "$PY" -c "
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
  echo "BRIGHT_SELFTEST_OK $line" > /dev/console 2>/dev/null
else
  echo "BRIGHT_SELFTEST_FAIL rc=$rc $line" > /dev/console 2>/dev/null
fi
exit 0
