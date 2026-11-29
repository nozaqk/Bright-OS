#!/bin/sh
# Runs as root at the end of Tiny Core boot (see /opt/bootlocal.sh in core.gz).
# The boot test waits for these lines on the serial console.
echo "BRIGHT_OS_BOOT_OK release=$(cat /etc/bright-release 2>/dev/null | tr '\n' ' ')" > /dev/console 2>/dev/null
echo "BRIGHT_OS_BOOT_OK" > /dev/ttyS0 2>/dev/null
# Runs the GTK self-test if present. Base images have no Python, so it reports that.
[ -x /opt/bright-selftest.sh ] && /opt/bright-selftest.sh
exit 0
