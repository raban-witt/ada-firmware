"""Run with python3 -m unittest tools.test_bench_go_reliability."""

import csv
import io
import json
import tempfile
import unittest
from contextlib import nullcontext, redirect_stdout
from pathlib import Path
from unittest.mock import patch

from tools import ada, bench_go_reliability as bench
from tools.test_bench_prepare import snapshot

MAC = "10:00:3B:DB:82:C9"
KEY = "00000011 00000001"
START = "OK PREPARING " + KEY
READY = "OK READY " + KEY + " 3000 1"
PENDING = START + " ready=0/6 unconfirmed=0"
IDLE = "OK IDLE"
PONG = "OK PONG " + MAC


def stats(stored=0, **changes):
    data = snapshot(stored)
    go = data["go"] = dict.fromkeys(bench.COUNTERS, 0)
    go.update(received=2 * stored, submitted=stored, applied=stored, duplicates=stored)
    go.update(changes)
    for name, counter in bench.TIMINGS.items():
        go[name] = dict(count=go[counter], total_us=20 * go[counter], max_us=20)
    return data


class StatsTests(unittest.TestCase):
    def compare(self, end):
        return bench.compare(stats(), end, "ready", 2, 2)

    def test_all_three_copies_received(self):
        result = self.compare(stats(2, received=6, duplicates=4))
        self.assertEqual(result["unique_applications"], 2)
        self.assertEqual(result["issues"], [])

    def test_partial_reception_still_delivers_every_cue(self):
        result = self.compare(stats(2, received=3, duplicates=1))
        self.assertEqual(result["unique_applications"], 2)
        self.assertEqual(result["issues"], [])

    def test_missing_all_copies(self):
        result = self.compare(stats(2, received=2, duplicates=1, submitted=1, applied=1))
        self.assertEqual(result["unique_applications"], 1)
        self.assertTrue(result["issues"])

    def test_full_queue_then_success(self):
        result = self.compare(stats(2, duplicates=1, output_full=1))
        self.assertEqual(result["issues"], ["output_full"])
        self.assertEqual(result["unique_applications"], 2)

    def test_missing_and_repeated_application_do_not_cancel_out(self):
        result = self.compare(stats(2, repeated_applications=1))
        self.assertEqual(result["unique_applications"], 1)
        self.assertIn("repeated_applications", result["issues"])

    def test_missing_after_submission(self):
        result = self.compare(stats(2, applied=1))
        self.assertIn("submitted != applied", result["issues"])

    def test_unknown_and_queue_drops(self):
        result = self.compare(stats(2, duplicates=0, unknown=1, queue_dropped=1))
        self.assertCountEqual(result["issues"], ["unknown", "queue_dropped"])

    def test_bad_stats(self):
        bad = stats(2)
        bad["go"]["processing"]["count"] = 1
        for data in (snapshot(), stats(2, applied=True), stats(2, received=3),
                     stats(2, received=7, duplicates=5), bad):
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.compare(data)

    def test_restart_or_wrap(self):
        with self.assertRaisesRegex(ValueError, "decreased"):
            bench.compare(stats(5), stats(2), "immediate", 2, 2)

    def test_window_deltas(self):
        result = bench.compare(stats(5), stats(7), "immediate", 2, 2)
        self.assertEqual(result["go"]["received"], 4)
        self.assertEqual(result["go"]["application"]["total_us"], 40)

    def test_skipped_prepare_is_not_a_lost_go(self):
        result = bench.compare(stats(), stats(1), "ready", 2, 1)
        self.assertEqual(result["skipped"], 1)
        self.assertEqual(result["issues"], ["skipped unconfirmed Prepare"])


class FlowTests(unittest.TestCase):
    def setUp(self):
        sleep = patch.object(bench.time, "sleep")
        sleep.start()
        self.addCleanup(sleep.stop)
        request = patch.object(ada, "request")
        self.request = request.start()
        self.addCleanup(request.stop)

    def commands(self):
        return [call.args[1] for call in self.request.call_args_list]

    def test_ready_waits_for_matching_ack(self):
        self.request.side_effect = [START, START, READY, bench.CONFIRMED, IDLE]
        bench.sample(1, "ready", b"", None)
        self.assertEqual(self.commands(), ["prepare", "status", "status", "go " + KEY, "status"])

    def test_ready_never_triggers_unconfirmed(self):
        self.request.side_effect = [START, "OK UNCONFIRMED " + KEY + " - 3"]
        row = bench.sample(1, "ready", b"", None)
        self.assertEqual(row[-2:], ("SKIPPED", None))
        self.assertEqual(self.commands(), ["prepare", "status"])

    def test_immediate_does_not_poll_before_go(self):
        for reply in (bench.CONFIRMED, bench.UNCONFIRMED):
            self.request.reset_mock()
            self.request.side_effect = [START, reply, IDLE]
            bench.sample(1, "immediate", b"", None)
            self.assertEqual(self.commands(), ["prepare", "go " + KEY, "status"])

    def test_no_retry_after_timeout(self):
        self.request.side_effect = [START, PENDING, TimeoutError()]
        with self.assertRaises(TimeoutError):
            bench.sample(1, "preparing", b"", None)
        self.assertEqual(self.commands(), ["prepare", "status", "go " + KEY])

    def test_wrong_session_or_missed_phase_prevents_go(self):
        for reply in (PENDING.replace("00000011", "00000012"), READY, START):
            self.request.reset_mock()
            self.request.side_effect = [START, reply]
            with self.assertRaises(OSError):
                bench.sample(1, "preparing", b"", None)
            self.assertEqual(self.commands(), ["prepare", "status"])

    def test_reused_key_prevents_go(self):
        self.request.side_effect = [START]
        with self.assertRaises(OSError):
            bench.sample(1, "immediate", b"", (17, 1))
        self.assertEqual(self.commands(), ["prepare"])

    def test_full_run(self):
        self.request.side_effect = ["OK ECHO", IDLE, PONG,
            START, READY, bench.CONFIRMED, IDLE,
            START[:-1] + "2", bench.UNCONFIRMED, IDLE,
            START[:-1] + "3", PENDING.replace(KEY, KEY[:-1] + "3"), bench.UNCONFIRMED, IDLE]
        with tempfile.TemporaryDirectory() as path, redirect_stdout(io.StringIO()), \
                patch.object(ada, "console", return_value=nullcontext(1)), \
                patch.object(bench.prepare, "read_stats", side_effect=[
                    stats(), stats(1), stats(1), stats(2), stats(2), stats(3)]) as http:
            bench.main(["port", "-n", "1", "--output-dir", path])
            data = json.loads(next(Path(path).glob("*.json")).read_text())
            self.assertTrue(data["complete"])
            self.assertEqual(http.call_count, 6)
            with next(Path(path).glob("*.csv")).open() as file:
                rows = list(csv.DictReader(file))
            self.assertEqual([r["phase"] for r in rows], list(bench.PHASES))
            commands = [c.kwargs["payload"] for c in self.request.call_args_list
                        if c.args[1] == "prepare"]
            single, multi, _ = bench.latency.payloads(MAC)
            self.assertEqual(commands, [single, single, multi])

    def test_incomplete_files_survive_timeout(self):
        self.request.side_effect = ["OK ECHO", IDLE, PONG, START, READY, TimeoutError()]
        with tempfile.TemporaryDirectory() as path, redirect_stdout(io.StringIO()), \
                patch.object(ada, "console", return_value=nullcontext(1)), \
                patch.object(bench.prepare, "read_stats", return_value=stats()):
            with self.assertRaises(TimeoutError):
                bench.main(["port", "-n", "1", "--output-dir", path])
            data = json.loads(next(Path(path).glob("*.json")).read_text())
            self.assertFalse(data["complete"])
            self.assertIn("before", data["phases"]["ready"])


if __name__ == "__main__":
    unittest.main()
