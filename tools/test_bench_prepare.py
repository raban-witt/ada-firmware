"""Run with python3 -m unittest tools.test_ada tools.test_bench_prepare."""

import csv
import io
import json
import tempfile
import unittest
from contextlib import nullcontext, redirect_stdout
from pathlib import Path
from unittest.mock import call, patch

from tools import ada, bench_prepare as bench


def result(cue, attempts=1, state="READY", session=34):
    return ada.PrepareResult(session, cue, state, 2800 if state == "READY" else None, attempts)


def snapshot(count=0):
    stats = dict.fromkeys(bench.COUNTERS, 0)
    stats.update(received=count, stored=count, ack_sent=count)
    for name in bench.TIMINGS:
        stats[name] = dict(count=count, total_us=count * 10, max_us=10 if count else 0)
    stats["rssi"] = dict(window=1, count=0, total_dbm=0, min_dbm=0, max_dbm=0)
    return {"prepare": stats}


class AnalysisTests(unittest.TestCase):
    def test_conditional_failures_and_streak(self):
        results = [result(1), result(2, 2), result(3, 3), result(4, 3, "UNCONFIRMED"),
                   result(5, 3, "UNCONFIRMED"), result(6), result(7, 1, "FAILED")]
        outcomes, counts, failures, longest = bench.summarize(
            [bench.Sample(r, 0, 0, 0) for r in results])
        self.assertEqual(outcomes, {"READY": 4, "UNCONFIRMED": 2, "FAILED": 1})
        self.assertEqual(counts, {1: 3, 2: 1, 3: 3})
        self.assertEqual(failures, [(4, 6), (3, 4), (2, 3)])
        self.assertEqual(longest, 2)

    def test_empty_denominators(self):
        self.assertEqual(bench.ratio(0, 0), "n/a")
        self.assertEqual(bench.summarize([bench.Sample(result(1), 0, 0, 0)])[2],
                         [(0, 1), (0, 0), (0, 0)])

    def test_snapshot_delta(self):
        end = snapshot(5)
        end["prepare"].update(stored=4, duplicates=1, received=6, queue_dropped=1,
                              ack_sent=4, ack_failed=1)
        end["prepare"]["ack"]["max_us"] = 20
        delta = bench.compare_stats(snapshot(2), end, 5)
        self.assertEqual(delta["received"], 4)
        self.assertEqual(delta["stored"], 2)
        self.assertEqual(delta["ack_failed"], 1)
        self.assertEqual(delta["ack"], dict(count=3, total_us=30, max_since_boot_us=20))

    def test_restart_or_inconsistent_snapshot(self):
        with self.assertRaises(ValueError):
            bench.compare_stats(snapshot(3), snapshot(2), 5)
        for key in ("received", "ack_sent", "stored", "queue_dropped"):
            end = snapshot(2)
            end["prepare"][key] += 1
            with self.subTest(key=key), self.assertRaises(ValueError):
                bench.compare_stats(snapshot(), end, 5)
        with self.assertRaises(ValueError):
            bench.compare_stats(snapshot(), snapshot(4), 3)
        end = snapshot(3)
        end["prepare"]["ack"]["count"] = 2
        with self.assertRaises(ValueError):
            bench.compare_stats(snapshot(), end, 4)

    def test_http_schema(self):
        valid = snapshot()
        invalid = snapshot()
        invalid["prepare"]["received"] = True
        for data in ("not json", "{}", "[]", json.dumps(invalid)):
            with patch.object(bench, "urlopen", return_value=io.StringIO(data)):
                with self.assertRaises(ValueError):
                    bench.read_stats("http://receiver")
        with patch.object(bench, "urlopen", return_value=io.StringIO(json.dumps(valid))) as get:
            self.assertEqual(bench.read_stats("http://receiver/"), valid)
            get.assert_called_once_with("http://receiver/stats", timeout=10)

    def test_begin_rssi_posts_empty_action(self):
        data = io.StringIO(json.dumps(snapshot(42)))
        with patch.object(bench, "urlopen", return_value=data) as post:
            bench.read_stats("http://receiver/", begin_rssi=True)
        request = post.call_args.args[0]
        self.assertEqual(request.full_url, "http://receiver/stats")
        self.assertEqual(request.get_method(), "POST")
        self.assertEqual(request.get_header("X-ada-action"), "begin-rssi")
        self.assertIsNone(request.data)

    def test_invalid_rssi(self):
        for fields in (dict(total_dbm=-2), dict(count=True), dict(min_dbm=-129),
                       dict(count=1, total_dbm=-70, min_dbm=-60, max_dbm=-40),
                       dict(count=1, total_dbm=-35, min_dbm=-55, max_dbm=-35)):
            data = snapshot(1)
            data["prepare"]["rssi"].update(fields)
            with self.subTest(fields=fields), patch.object(
                    bench, "urlopen", return_value=io.StringIO(json.dumps(data))):
                with self.assertRaisesRegex(ValueError, "RSSI|counter"):
                    bench.read_stats("http://receiver")

    def test_reject_stale_baseline(self):
        data = snapshot(1)
        data["prepare"]["rssi"].update(count=1, total_dbm=-35, min_dbm=-35, max_dbm=-35)
        with patch.object(bench, "urlopen", return_value=io.StringIO(json.dumps(data))):
            with self.assertRaisesRegex(ValueError, "RSSI"):
                bench.read_stats("http://receiver", begin_rssi=True)

    def test_window_changed_or_oversampled(self):
        end = snapshot(11)
        end["prepare"]["rssi"]["window"] = 2
        with self.assertRaisesRegex(ValueError, "window"):
            bench.compare_stats(snapshot(10), end, 1)
        end["prepare"]["rssi"].update(window=1, count=2)
        with self.assertRaisesRegex(ValueError, "RSSI"):
            bench.compare_stats(snapshot(10), end, 1)

    def test_http_only_retry(self):
        with patch.object(bench, "read_stats", side_effect=[TimeoutError(), snapshot()]), \
                patch.object(bench.sys.stdin, "isatty", return_value=True), \
                patch("builtins.input", return_value=""), patch.object(bench.sys, "stderr", io.StringIO()):
            self.assertEqual(bench.final_snapshot("http://receiver"), snapshot())

    def test_invalid_args(self):
        for args in (["-n", "0"], ["--gap-ms", "-1"], ["--gap-ms", "5", "1"],
                     ["--gap-ms", "1", "2", "3"]):
            with patch.object(bench.sys, "stderr", io.StringIO()), self.assertRaises(SystemExit):
                bench.parse_args(["port", *args])

    def test_usb_result_preserves_hex_key(self):
        replies = ["OK PREPARING 00000022 000000AB", "OK READY 00000022 000000AB 2800 2"]
        with patch.object(ada, "request", side_effect=replies), patch.object(ada.time, "sleep"):
            self.assertEqual(ada.measure_prepare(1, b"x"), result(171, 2))


class BenchmarkTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.path = Path(work.name)
        self.pong = "OK PONG 10:00:3B:DB:82:C9"
        self.output = io.StringIO()

    def run_series(self, results, after, *options):
        with patch.object(ada, "console", return_value=nullcontext(1)), \
                patch.object(ada, "handshake"), \
                patch.object(ada, "request", side_effect=["OK IDLE", self.pong, self.pong]) as req, \
                patch.object(ada, "measure_prepare", side_effect=results) as measure, \
                patch.object(bench, "read_stats", side_effect=[snapshot(), after]) as read, \
                redirect_stdout(self.output):
            self.req, self.measure, self.read = req, measure, read
            bench.main(["port", "--output-dir", str(self.path), "-n", str(len(results)), *options])

    def files(self):
        with next(self.path.glob("*.csv")).open() as file:
            rows = list(csv.DictReader(file))
        return rows, json.loads(next(self.path.glob("*.json")).read_text())

    def test_offline_unconfirmed_then_ready(self):
        with patch("builtins.input") as prompt:
            self.run_series([result(3, 3, "UNCONFIRMED"), result(4, 2)], snapshot(1), "--offline")
        self.assertEqual(prompt.call_count, 2)
        self.assertEqual(self.read.call_count, 2)
        self.assertEqual(self.req.call_args_list, [call(1, "status"), call(1, "ping"), call(1, "ping")])
        off = ada.usb.encode_cue([{"mac": self.pong.split()[-1], "update": ada.OFF}])
        self.assertEqual(self.measure.call_args_list, [call(1, off)] * 2)
        rows, meta = self.files()
        self.assertTrue(meta["offline"] and meta["complete"])
        self.assertEqual(meta["after"], snapshot(1))
        self.assertEqual(rows[0]["latency_us"], "")
        self.assertEqual(rows[1]["cue_id"], "4")
        self.assertIn("Missing before RX counter: 4", self.output.getvalue())

    def test_negative_rssi_and_missing_metadata(self):
        end = snapshot(3)
        end["prepare"]["rssi"].update(count=2, total_dbm=-113, min_dbm=-71, max_dbm=-42)
        self.run_series([result(1), result(2), result(3)], end)
        self.assertIn("RSSI (dBm), n=2/3: min -71, mean -56.5, max -42", self.output.getvalue())
        self.assertEqual(self.files()[1]["after"], end)
        self.assertEqual(self.read.call_args_list,
                         [call("http://192.168.4.1", begin_rssi=True), call("http://192.168.4.1")])

    def test_all_missing(self):
        self.run_series([result(i, 3, "UNCONFIRMED") for i in range(1, 4)], snapshot())
        self.assertIn("Longest UNCONFIRMED streak: 3", self.output.getvalue())
        self.assertIn("READY 0/3", self.output.getvalue())
        self.assertIn("RSSI (dBm): no samples (0/0)", self.output.getvalue())

    def test_success_and_actual_gap(self):
        with patch.object(bench.time, "sleep") as sleep, patch.object(
                bench.time, "monotonic_ns", side_effect=[1000, 4000, 100009000, 100010000]):
            self.run_series([result(1), result(2)], snapshot(2), "--gap-ms", "100")
        sleep.assert_called_once_with(0.1)
        rows, meta = self.files()
        self.assertEqual(rows[1]["gap_us"], "100005")
        self.assertEqual(rows[1]["started_us"], "100008")
        self.assertEqual(rows[0]["elapsed_us"], "3")
        self.assertEqual(meta["gap_ms"], [100, 100])

    def test_random_gap(self):
        with patch.object(bench.time, "sleep") as sleep:
            self.run_series([result(1), result(2), result(3)], snapshot(3),
                            "--seed", "42", "--gap-ms", "50", "250")
        rng = bench.random.Random(42)
        self.assertEqual(sleep.call_args_list, [call(rng.randint(50, 250) / 1000) for _ in range(2)])

    def test_failed_recorded_without_retry(self):
        with self.assertRaisesRegex(RuntimeError, "FAILED"):
            self.run_series([result(1, 1, "FAILED"), result(2)], snapshot())
        rows, meta = self.files()
        self.assertFalse(meta["complete"])
        self.assertEqual([r["state"] for r in rows], ["FAILED"])
        self.assertEqual(self.measure.call_count, 1)

    def test_session_change(self):
        with self.assertRaisesRegex(RuntimeError, "session"):
            self.run_series([result(1), result(2, session=35)], snapshot(2))

    def test_skipped_key(self):
        with self.assertRaisesRegex(RuntimeError, "cue"):
            self.run_series([result(1), result(3)], snapshot(2))

    def test_interrupt_preserves_partial_files(self):
        with self.assertRaises(KeyboardInterrupt):
            self.run_series([result(1), KeyboardInterrupt()], snapshot())
        rows, meta = self.files()
        self.assertEqual(len(rows), 1)
        self.assertEqual(meta["before"], snapshot())
        self.assertFalse(meta["complete"])

    def test_lost_usb_no_ping_after_timeout(self):
        with self.assertRaises(TimeoutError):
            self.run_series([TimeoutError(), result(1)], snapshot())
        self.assertEqual(self.req.call_count, 2)
        self.assertEqual(self.measure.call_count, 1)

    def test_invalid_comparison_keeps_both_snapshots(self):
        with self.assertRaisesRegex(ValueError, "Fewer stored"):
            self.run_series([result(1)], snapshot())
        rows, meta = self.files()
        self.assertEqual(len(rows), 1)
        self.assertFalse(meta["complete"])
        self.assertEqual(meta["after"], snapshot())

    def test_existing_cue_is_preserved(self):
        with patch.object(ada, "console", return_value=nullcontext(1)), \
                patch.object(ada, "handshake"), redirect_stdout(self.output), \
                patch.object(ada, "request", return_value="OK UNCONFIRMED 1 1 - 3") as req:
            with self.assertRaisesRegex(RuntimeError, "clear with ping"):
                bench.main(["port", "--output-dir", str(self.path)])
        req.assert_called_once_with(1, "status")

    def test_lost_final_http_keeps_csv(self):
        with patch.object(bench.sys.stdin, "isatty", return_value=False), \
                patch.object(bench.sys, "stderr", io.StringIO()), self.assertRaises(TimeoutError):
            self.run_series([result(1)], TimeoutError())
        rows, meta = self.files()
        self.assertEqual(len(rows), 1)
        self.assertFalse(meta["complete"])
        self.assertIsNone(meta["after"])
        self.assertEqual(self.measure.call_count, 1)
