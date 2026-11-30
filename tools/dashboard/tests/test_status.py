"""Tests for status.py parsing. They use fake /proc text, so they run anywhere."""

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE))

import status  # noqa: E402


class CpuTests(unittest.TestCase):

    def test_busy_share_of_the_interval(self):
        # busy 300 of 1000 total jiffies in the interval -> 30%
        self.assertEqual(status.cpu_percent(100, 500, 400, 1500), 30.0)

    def test_no_time_elapsed_is_zero(self):
        self.assertEqual(status.cpu_percent(1, 10, 1, 10), 0.0)

    def test_reads_the_aggregate_line(self):
        with tempfile.NamedTemporaryFile("w", delete=False) as fh:
            fh.write("cpu  100 0 100 700 100 0 0 0 0 0\ncpu0 1 0 1 1 1 0 0 0 0 0\n")
        try:
            busy, total = status.read_cpu_totals(fh.name)
        finally:
            os.unlink(fh.name)
        self.assertEqual((busy, total), (200, 1000))


class MemoryTests(unittest.TestCase):

    def test_used_share_uses_available_memory(self):
        text = "MemTotal: 8192000 kB\nMemFree: 100 kB\nMemAvailable: 6144000 kB\n"
        percent, total_mb = status.parse_meminfo(text)
        self.assertEqual(percent, 25.0)
        self.assertEqual(total_mb, 8000)

    def test_missing_total_is_unknown(self):
        self.assertEqual(status.parse_meminfo("Foo: 1 kB\n"), (None, None))


class NetworkTests(unittest.TestCase):

    def test_sums_non_loopback_interfaces(self):
        text = (
            "Inter-|   Receive                                                |  Transmit\n"
            " face |bytes    packets errs drop fifo frame compressed multicast|bytes    packets\n"
            "    lo: 999 1 0 0 0 0 0 0 999 1 0 0 0 0 0 0\n"
            "  eth0: 1000 1 0 0 0 0 0 0 2000 1 0 0 0 0 0 0\n"
            " wlan0: 500 1 0 0 0 0 0 0 700 1 0 0 0 0 0 0\n"
        )
        with tempfile.NamedTemporaryFile("w", delete=False) as fh:
            fh.write(text)
        try:
            self.assertEqual(status.read_net_bytes(fh.name), (1500, 2700))
        finally:
            os.unlink(fh.name)

    def test_only_loopback_is_unknown(self):
        text = "h1\nh2\n    lo: 9 1 0 0 0 0 0 0 9 1 0 0 0 0 0 0\n"
        with tempfile.NamedTemporaryFile("w", delete=False) as fh:
            fh.write(text)
        try:
            self.assertIsNone(status.read_net_bytes(fh.name))
        finally:
            os.unlink(fh.name)

    def test_missing_file_is_unknown(self):
        self.assertIsNone(status.read_net_bytes("/nonexistent/net/dev"))


class SensorTests(unittest.TestCase):

    def test_no_thermal_zones_is_unknown(self):
        with mock.patch.object(status.glob, "glob", return_value=[]):
            self.assertIsNone(status.temperature_c())

    def test_reports_the_highest_zone(self):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, value in (("a", "41000"), ("b", "57500")):
                p = Path(d) / name
                p.write_text(value + "\n")
                paths.append(str(p))
            with mock.patch.object(status.glob, "glob", return_value=paths):
                self.assertEqual(status.temperature_c(), 57.5)

    def test_uptime_and_process_count(self):
        with tempfile.TemporaryDirectory() as d:
            up = Path(d) / "uptime"
            up.write_text("1234.56 99.0\n")
            self.assertEqual(status.uptime_seconds(str(up)), 1234)
            for name in ("1", "22", "x"):
                (Path(d) / name).mkdir()
            self.assertEqual(status.process_count(d), 2)


class OutputTests(unittest.TestCase):

    def test_writes_valid_json_atomically(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "status.json"
            status.write_atomic(str(out), {"cpu": 1.0, "updated": 5})
            self.assertEqual(json.loads(out.read_text()), {"cpu": 1.0, "updated": 5})
            self.assertFalse((Path(d) / "status.json.tmp").exists())


if __name__ == "__main__":
    unittest.main()
