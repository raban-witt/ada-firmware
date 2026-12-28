"""Run with python3 -m unittest tools.test_bench_latency."""

import csv
import io
import struct
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

from tools import ada, bench_latency as bench

MAC = "10:00:3B:DB:82:C9"
KEY = struct.pack("<II", 54, 7)
START = b"\x03" + KEY
PENDING = START + bytes([6, 1, 0])
DONE = b"\x05" + KEY + struct.pack("<I3B", 16, 6, 1, 5)
READY = b"\x04" + KEY + struct.pack("<IQ3B", 1, 3200, 1, 1, 0)
IDLE = b"\x02"
PONG = b"\x00" + ada.usb.unicast(MAC)


class LatencyTests(unittest.TestCase):
    def setUp(self):
        self.data = bench.payloads(MAC)
        self.now = 0.0
        self.commands = []
        self.replies = []

        def exchange(fd, name, payload, timeout):
            self.commands.append((name, payload))
            self.advance(0.003 if name in ("go", "direct") else 0.001)
            reply = self.replies.pop(0)
            if isinstance(reply, Exception):
                raise reply
            return reply

        for obj, name, fn in [(ada, "exchange", exchange),
                              (bench.time, "monotonic", lambda: self.now),
                              (bench.time, "sleep", self.advance)]:
            mock = patch.object(obj, name, fn)
            mock.start()
            self.addCleanup(mock.stop)

    def advance(self, seconds):
        self.now += seconds

    def test_immediate_go_uses_key_without_status(self):
        self.replies = [START, b"\x01", IDLE]
        row = bench.sample(1, "go", "immediate", self.data)
        self.assertEqual(self.commands, [("prepare", self.data[1]), ("go", KEY), ("status", b"")])
        self.assertAlmostEqual(row["rtt_ms"], 3)
        self.assertIsNone(row["terminal_reply_ms"])

    def test_finished_includes_polling_but_rtt_does_not(self):
        self.replies = [START, PENDING, DONE, b"\x01", IDLE]
        row = bench.sample(1, "go", "finished", self.data)
        self.assertAlmostEqual(row["last_pending_request_ms"], 141)
        self.assertAlmostEqual(row["terminal_reply_ms"], 145)
        self.assertAlmostEqual(row["rtt_ms"], 3)

    def test_direct_does_not_trigger_go_or_time_cleanup(self):
        self.replies = [START, PENDING, b"\x00", PENDING, DONE]
        row = bench.sample(1, "direct", "preparing", self.data)
        self.assertEqual(self.commands[2], ("direct", ada.usb.encode_direct(dict(mac=MAC, update=ada.OFF))))
        self.assertEqual([name for name, _ in self.commands],
                         ["prepare", "status", "direct", "status", "status"])
        self.assertAlmostEqual(row["rtt_ms"], 3)

    def test_missed_phase_stops_before_go(self):
        self.replies = [START, DONE]
        with self.assertRaisesRegex(OSError, "Missed"):
            bench.sample(1, "go", "preparing", self.data)

    def test_wrong_key_stops_before_go(self):
        self.replies = [START, PENDING.replace(KEY, struct.pack("<II", 54, 8))]
        with self.assertRaisesRegex(OSError, "Unexpected status"):
            bench.sample(1, "go", "preparing", self.data)

    def test_no_retry_after_go_timeout(self):
        self.replies = [START, TimeoutError()]
        with self.assertRaises(TimeoutError):
            bench.sample(1, "go", "immediate", self.data)
        self.assertEqual(len(self.commands), 2)

    def test_direct_must_preserve_key(self):
        self.replies = [START, READY, b"\x00", IDLE]
        with self.assertRaisesRegex(OSError, "Unexpected status"):
            bench.sample(1, "direct", "ready", self.data)

    def test_unexpected_discovery_stops_before_prepare(self):
        self.replies = [b"\x00", IDLE, b"\x00" + bytes(6)]
        with self.assertRaisesRegex(OSError, "PONG"):
            bench.benchmark(1, MAC, 1, io.StringIO())

    def test_full_round(self):
        self.replies = [b"\x00", IDLE, PONG,
                        START, READY, b"\x00", IDLE, START, READY, b"\x00", READY,
                        START, DONE, b"\x01", IDLE, START, DONE, b"\x00", DONE,
                        START, PENDING, b"\x01", IDLE, START, PENDING, b"\x00", DONE,
                        START, b"\x01", IDLE, START, b"\x00", DONE, PONG, IDLE]
        output = io.StringIO()
        with redirect_stdout(io.StringIO()):
            bench.benchmark(1, MAC, 1, output)
        self.assertFalse(self.replies)
        rows = list(csv.DictReader(io.StringIO(output.getvalue())))
        self.assertEqual([(r["command"], r["phase"]) for r in rows], bench.CASES)
        self.assertEqual([p[0] for name, p in self.commands if name == "prepare"],
                         [1, 1, 6, 6, 6, 6, 6, 6])


if __name__ == "__main__":
    unittest.main()
