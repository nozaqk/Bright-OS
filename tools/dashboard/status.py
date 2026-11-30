#!/usr/bin/env python3
"""Write live system status for the Bright OS dashboard as JSON.

Usage: status.py [output.json] [--interval SECONDS] [--once]

Reads CPU, memory and disk usage from the kernel (/proc and statvfs). The
dashboard page reads the JSON file it writes. Runs without root and needs no
third-party packages.
"""

import argparse
import json
import os
import time


def read_cpu_totals():
    """Return (busy, total) jiffies from the aggregate line of /proc/stat."""
    with open("/proc/stat", encoding="utf-8") as fh:
        fields = fh.readline().split()[1:]
    values = [int(v) for v in fields]
    idle = values[3] + (values[4] if len(values) > 4 else 0)  # idle + iowait
    total = sum(values)
    return total - idle, total


def cpu_percent(interval):
    busy1, total1 = read_cpu_totals()
    time.sleep(interval)
    busy2, total2 = read_cpu_totals()
    delta_total = total2 - total1
    if delta_total <= 0:
        return 0.0
    return round(100.0 * (busy2 - busy1) / delta_total, 1)


def memory_percent():
    info = {}
    with open("/proc/meminfo", encoding="utf-8") as fh:
        for line in fh:
            key, _, rest = line.partition(":")
            info[key] = int(rest.split()[0])  # kB
    total = info["MemTotal"]
    available = info.get("MemAvailable", info.get("MemFree", 0))
    used = total - available
    return round(100.0 * used / total, 1) if total else 0.0, round(total / 1024)


def disk_percent(path="/"):
    st = os.statvfs(path)
    total = st.f_blocks * st.f_frsize
    free = st.f_bavail * st.f_frsize
    if total == 0:
        return 0.0
    return round(100.0 * (total - free) / total, 1)


def collect(interval):
    ram, ram_total_mb = memory_percent()
    return {
        "cpu": cpu_percent(interval),
        "ram": ram,
        "ram_total_mb": ram_total_mb,
        "disk": disk_percent("/"),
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
                        help="seconds to sample CPU over (default 1)")
    parser.add_argument("--once", action="store_true", help="write once and exit")
    args = parser.parse_args()

    while True:
        write_atomic(args.output, collect(args.interval))
        if args.once:
            return
        time.sleep(max(0.0, 5.0 - args.interval))


if __name__ == "__main__":
    main()
