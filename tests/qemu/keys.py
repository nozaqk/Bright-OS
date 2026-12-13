#!/usr/bin/env python3
"""Types the shell test session into the QEMU guest (ADR 0018).

Waits for "shell: ready" in the serial log, then sends each command through the QEMU
monitor as sendkey events, one key at a time, with a short pause so the polled keyboard
keeps up. Exits after the last command. Usage: keys.py SERIAL_LOG MONITOR_SOCKET
"""

import socket
import sys
import time

COMMANDS = [
    "help",
    "echo shell-ok",
    "ls",
    "cat alpha",
    "get theme",
    "set theme dark",
    "get theme",
    "mem",
    "uptime",
    "ask what is bright",
    "run echo tool-ok",
    "bogus",
    "disks",
    "install",
    "install 1",
    "install 2",
    "install erase disk 2 qemu harddisk 4096",
    "install 3",
    "install erase disk 3 qemu harddisk 133154",
    "install erase disk 0 qemu harddisk 8191",
    "disks",
    "install erase disk 0 qemu harddisk 8192",
    "disks",
    "audit",
    "exit",
]

KEY_NAMES = {" ": "spc", "-": "minus", ".": "dot", "/": "slash"}
PAUSE_SECONDS = 0.03


def wait_ready(log, timeout=120.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(log, "r", errors="replace") as f:
                if "shell: ready" in f.read():
                    return True
        except FileNotFoundError:
            pass
        time.sleep(0.2)
    return False


def connect(path, timeout=10.0):
    deadline = time.time() + timeout
    while True:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            s.connect(path)
            s.settimeout(0.05)
            return s
        except OSError:
            s.close()
            if time.time() > deadline:
                raise
            time.sleep(0.1)


def drain(s):
    try:
        while s.recv(4096):
            pass
    except (socket.timeout, OSError):
        pass


def key_name(c):
    if c in KEY_NAMES:
        return KEY_NAMES[c]
    if c.isalnum() and c.isascii():
        return c.lower()
    raise ValueError("no key name for %r" % c)


def main():
    if len(sys.argv) != 3:
        print("usage: keys.py SERIAL_LOG MONITOR_SOCKET", file=sys.stderr)
        return 2
    log, sock_path = sys.argv[1], sys.argv[2]
    if not wait_ready(log):
        print("keys: shell never reported ready", file=sys.stderr)
        return 1
    s = connect(sock_path)
    drain(s)
    for command in COMMANDS:
        for c in command + "\n":
            name = "ret" if c == "\n" else key_name(c)
            s.sendall(("sendkey %s\n" % name).encode())
            drain(s)
            time.sleep(PAUSE_SECONDS)
    s.close()
    print("keys: sent %d commands" % len(COMMANDS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
