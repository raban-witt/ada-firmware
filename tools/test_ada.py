"""Run from the repository root with python3 -m unittest tools.test_ada."""

import io
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

from tools import ada


@patch.object(ada.time, "sleep", return_value=None)
class PrepareBenchmarkTests(unittest.TestCase):
    def test_s3_latency_and_attempts(self, _sleep):
        replies = ["OK IDLE"]
        for i, (state, metrics) in enumerate([
            ("READY", "99000 3"),  # Excluded warm-up.
            ("READY", "2847 1"),
            ("UNCONFIRMED", "- 3"),
            ("FAILED", "- 2"),
        ], start=1):
            key = f"00000002 {i:08X}"
            replies.extend([f"OK PREPARING {key}", f"OK PREPARING {key}",
                            f"OK {state} {key} {metrics}"])

        output = io.StringIO()
        with patch.object(ada, "request", side_effect=replies) as request:
            with redirect_stdout(output):
                ada.benchmark_prepare(1, warmup=1, count=3)
        self.assertIn("READY 1/3", output.getvalue())
        self.assertIn("UNCONFIRMED 1  FAILED 1", output.getvalue())
        self.assertIn("median 2.847", output.getvalue())
        self.assertIn("retries=3", output.getvalue())
        for call in request.call_args_list:
            self.assertIn(call.args[1], ("prepare fade", "status"))

    def test_wrong_cue_rejected(self, _sleep):
        with patch.object(ada, "request", side_effect=[
            "OK PREPARING 00000002 00000001",
            "OK READY 00000002 00000002 1200 1",
        ]):
            with self.assertRaises(OSError):
                ada.measure_prepare(1)

    def test_existing_cue_not_replaced(self, _sleep):
        with patch.object(ada, "request", return_value="OK READY 00000002 00000001 0 1") as request:
            with redirect_stdout(io.StringIO()):
                ada.benchmark_prepare(1)
            request.assert_called_once_with(1, "status")
