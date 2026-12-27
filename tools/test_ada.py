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


class BinaryUsbTests(unittest.TestCase):
    def test_go_reference(self):
        payload = bytes.fromhex("ffffffff00000080")
        expected = bytes.fromhex("030678073412ffffffff0101068056859c1900")
        self.assertEqual(ada.usb.encode(6, 0x12340078, payload), expected)
        self.assertEqual(ada.usb.decode(expected[:-1]), (6, 0x12340078, payload))

    def test_boundaries(self):
        for size in (0, 248, 249, 250, 253, 254, 255, 508, 4096):
            for value in (0, 255):
                payload = bytes([value]) * size
                frame = ada.usb.encode(1, 0xFFFFFFFF, payload)
                self.assertEqual(frame.count(0), 1)
                self.assertEqual(frame[-1], 0)
                self.assertEqual(ada.usb.decode(frame[:-1]), (1, 0xFFFFFFFF, payload))
        with self.assertRaises(ValueError):
            ada.usb.encode(1, 0, bytes(4097))

    def test_reject_invalid(self):
        packet = ada.usb.encode(1, 123)[:-1]
        for i in range(len(packet)):
            bad = bytearray(packet)
            bad[i] ^= 0x40
            self.assertIsNone(ada.usb.decode(bad))
        for bad in (b"", b"\x00", b"\x03\x01", packet + b"\x00", packet[:-1]):
            self.assertIsNone(ada.usb.decode(bad))

    def test_reply_validation(self):
        self.assertEqual(ada.usb.reply("ping all", bytes.fromhex("00010203ffaabb")),
                         "OK ALL 010203 FFAABB")
        self.assertEqual(ada.usb.reply("go", b"\x01"), "OK BROADCAST UNCONFIRMED")
        self.assertEqual(ada.usb.reply("go", b"\x89"), "ERR RADIO_FAULT")
        for command, data in [("ping", b"\0"), ("echo", b"\0\0"),
                              ("go", b"\x02"), ("status", b"\x04" + bytes(20)),
                              ("prepare fade", b"\x03" + bytes(8))]:
            with self.assertRaises(OSError):
                ada.usb.reply(command, data)

    def test_fragmentation_partial_writes_and_stale_replies(self):
        sent = bytearray()

        def write(_, chunk):
            sent.extend(chunk[:3])
            return len(chunk[:3])

        frame = ada.usb.encode(0x81, 77, b"\x00")
        chunks = [b"log\0", ada.usb.encode(0x81, 76, b"\x00"),
                  ada.usb.encode(0x82, 77, b"\x00") + frame[:4], frame[4:]]
        with patch.object(ada.secrets, "randbits", return_value=77), \
                patch.object(ada.select, "select", return_value=([1], [1], [])), \
                patch.object(ada.os, "write", side_effect=write), \
                patch.object(ada.os, "read", side_effect=chunks):
            self.assertEqual(ada.request(1, "echo"), "OK ECHO")
        self.assertEqual(sent, ada.usb.encode(1, 77))

    def test_go_timeout_never_retries(self):
        with patch.object(ada.select, "select", side_effect=[([], [1], []), ([], [], [])]), \
                patch.object(ada.os, "write", side_effect=lambda _, data: len(data)) as send:
            with self.assertRaises(TimeoutError):
                ada.request(1, "go 00000011 00000001")
            self.assertEqual(send.call_count, 1)
