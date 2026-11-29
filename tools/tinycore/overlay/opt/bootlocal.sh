#!/bin/sh
# Runs as root at the end of Tiny Core boot (see /opt/bootlocal.sh in core.gz).
# Milestone 2 marker: the boot test waits for this line on the serial console.
echo "BRIGHT_OS_BOOT_OK release=$(cat /etc/bright-release 2>/dev/null | tr '\n' ' ')" > /dev/console 2>/dev/null
echo "BRIGHT_OS_BOOT_OK" > /dev/ttyS0 2>/dev/null
