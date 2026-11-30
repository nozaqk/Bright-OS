#!/usr/bin/env python3
"""Write live device status for the Bright OS dashboard as JSON.

Usage: status.py [output.json] [--interval SECONDS] [--once]

Reads usage from the kernel: CPU, memory, disk, network rates, temperature,
uptime and process count. Missing sources (no thermal sensor, no network
interface) are reported as null, not as zero. Needs no root and no third-party
packages.
"""

import argparse
import glob
import json
import os
import time

PROC = "/proc"


def read_cpu_totals(path=f"{PROC}/stat"):
    """Return (busy, total) jiffies from the aggregate line of /proc/stat."""
    with open(path, encoding="utf-8") as fh:
        fields = fh.readline().split()[1:]
    values = [int(v) for v in fields]
    idle = values[3] + (values[4] if len(values) > 4 else 0)  # idle + iowait
    return sum(values) - idle, sum(values)


def cpu_percent(busy1, total1, busy2, total2):
    delta_total = total2 - total1
    if delta_total <= 0:
        return 0.0
    return round(100.0 * (busy2 - busy1) / delta_total, 1)


def parse_meminfo(text):
    """Return (ram_percent, total_mb) from /proc/meminfo text."""
    info = {}
    for line in text.splitlines():
        key, _, rest = line.partition(":")
        parts = rest.split()
        if parts:
            info[key] = int(parts[0])  # kB
    total = info.get("MemTotal", 0)
    available = info.get("MemAvailable", info.get("MemFree", 0))
    if not total:
        return None, None
    return round(100.0 * (total - available) / total, 1), round(total / 1024)


def disk_percent(path="/"):
    st = os.statvfs(path)
    total = st.f_blocks * st.f_frsize
    free = st.f_bavail * st.f_frsize
    if total == 0:
        return None
    return round(100.0 * (total - free) / total, 1)


def read_net_bytes(path=f"{PROC}/net/dev"):
    """Return total (rx, tx) bytes across non-loopback interfaces, or None."""
    try:
        with open(path, encoding="utf-8") as fh:
            lines = fh.read().splitlines()[2:]
    except OSError:
        return None
    rx = tx = 0
    seen = False
    for line in lines:
        name, _, rest = line.partition(":")
        if not rest or name.strip() == "lo":
            continue
        fields = rest.split()
        rx += int(fields[0])
        tx += int(fields[8])
        seen = True
    return (rx, tx) if seen else None


def temperature_c():
    """Highest reading from the thermal zones, in degrees C, or None."""
    readings = []
    for path in glob.glob("/sys/class/thermal/thermal_zone*/temp"):
        try:
            with open(path, encoding="utf-8") as fh:
                readings.append(int(fh.read().strip()) / 1000.0)
        except (OSError, ValueError):
            continue
    return round(max(readings), 1) if readings else None


def uptime_seconds(path=f"{PROC}/uptime"):
    try:
        with open(path, encoding="utf-8") as fh:
            return int(float(fh.read().split()[0]))
    except (OSError, ValueError, IndexError):
        return None


def process_count(proc=PROC):
    try:
        return sum(1 for name in os.listdir(proc) if name.isdigit())
    except OSError:
        return None


def collect(interval):
    busy1, total1 = read_cpu_totals()
    net1 = read_net_bytes()
    start = time.monotonic()
    time.sleep(interval)
    busy2, total2 = read_cpu_totals()
    net2 = read_net_bytes()
    elapsed = max(time.monotonic() - start, 1e-6)

    with open(f"{PROC}/meminfo", encoding="utf-8") as fh:
        ram, ram_total_mb = parse_meminfo(fh.read())

    rate = None
    if net1 and net2:
        rate = {
            "rx_kbps": round((net2[0] - net1[0]) / elapsed / 1024, 1),
            "tx_kbps": round((net2[1] - net1[1]) / elapsed / 1024, 1),
        }

    return {
        "cpu": cpu_percent(busy1, total1, busy2, total2),
        "ram": ram,
        "ram_total_mb": ram_total_mb,
        "disk": disk_percent("/"),
        "temp_c": temperature_c(),
        "uptime_s": uptime_seconds(),
        "processes": process_count(),
        "network": rate,
        "updated": int(time.time()),
    }


def write_atomic(path, data):
    tmp = f"{path}.tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(data, fh)
    os.replace(tmp, path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("output", nargs="?", default="status.json")
    parser.add_argument("--interval", type=float, default=1.0,
                        help="seconds to sample CPU and network over (default 1)")
    parser.add_argument("--once", action="store_true", help="write once and exit")
    args = parser.parse_args()

    while True:
        write_atomic(args.output, collect(args.interval))
        if args.once:
            return
        time.sleep(max(0.0, 5.0 - args.interval))


if __name__ == "__main__":
    main()
