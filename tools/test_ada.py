"""Run from the repository root with python3 -m unittest tools.test_ada."""

import io
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

from tools import ada, bench_tx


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
                ada.benchmark_prepare(1, "02:00:00:00:00:01", warmup=1, count=3)
        self.assertIn("READY 1/3", output.getvalue())
        self.assertIn("UNCONFIRMED 1  FAILED 1", output.getvalue())
        self.assertIn("median 2.847", output.getvalue())
        self.assertIn("retries=3", output.getvalue())
        for call in request.call_args_list:
            self.assertIn(call.args[1], ("prepare", "status"))

    def test_wrong_cue_rejected(self, _sleep):
        with patch.object(ada, "request", side_effect=[
            "OK PREPARING 00000002 00000001",
            "OK READY 00000002 00000002 1200 1",
        ]):
            with self.assertRaises(OSError):
                ada.measure_prepare(1, b"cue")

    def test_existing_cue_not_replaced(self, _sleep):
        with patch.object(ada, "request", return_value="OK READY 00000002 00000001 0 1") as request:
            with redirect_stdout(io.StringIO()):
                ada.benchmark_prepare(1, "02:00:00:00:00:01")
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
        self.assertEqual(ada.usb.reply("ping all", bytes.fromhex("00020203040506020203040507")),
                         "OK ALL 02:02:03:04:05:06 02:02:03:04:05:07")
        self.assertEqual(ada.usb.reply("go", b"\x01"), "OK BROADCAST UNCONFIRMED")
        self.assertEqual(ada.usb.reply("go", b"\x89"), "ERR RADIO_FAULT")
        for command, data in [("ping", b"\0"), ("echo", b"\0\0"),
                              ("go", b"\x02"), ("status", b"\x04" + bytes(20)),
                              ("prepare", b"\x03" + bytes(8))]:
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


class MultiPrepareTests(unittest.TestCase):
    def test_wire_layout(self):
        cue = [
            {"mac": "02:02:03:04:05:06", "update": {"red": 42}},
            {"mac": "02:02:03:04:05:07",
             "update": {"blue": {"to": 7, "duration_us": 500}}},
        ]
        expected = bytes.fromhex("02 020203040506 0100 2a00 "
                                 "020203040507 2000 0700 f4010000 00")
        self.assertEqual(ada.usb.encode_cue(cue), expected)

    def test_maximum_payload(self):
        transition = {"from": 0, "to": 65535, "duration_us": 0xFFFFFFFF, "easing": 35}
        update = dict.fromkeys(ada.usb.PARAMETERS, transition)
        entries = [{"mac": f"02:00:00:00:00:{i:02X}", "update": update}
                   for i in range(64)]
        payload = ada.usb.encode_cue(entries)
        self.assertEqual(len(payload), 3969)
        self.assertEqual(payload[7:18], bytes.fromhex("ff0f 0000 ffff ffffffff 23"))
        packet = ada.usb.encode(11, 42, payload)
        self.assertEqual(ada.usb.decode(packet[:-1]), (11, 42, payload))
        with self.assertRaises(ValueError):
            ada.usb.encode_cue(entries + [{"mac": "02:00:00:00:00:40", "update": update}])

    def test_invalid_mac_or_count(self):
        def entry(mac):
            return {"mac": mac, "update": {"red": 1}}
        for cue in [[], {}, [entry("AA:BB:CC")], [entry("00:00:00:00:00:00")],
                    [entry("03:00:00:00:00:01")], [entry("FF:FF:FF:FF:FF:FF")],
                    [entry("02:00:00:00:00:AB"), entry("02:00:00:00:00:ab")]]:
            with self.subTest(cue=cue), self.assertRaises(ValueError):
                ada.usb.encode_cue(cue)

    def test_reject_invalid_updates(self):
        for value in [False, -1, 65536, 1.5, None, {}, {"to": 0},
                      {"to": 0, "duration_us": 0}, {"to": 0, "duration_us": 1, "easing": 36},
                      {"from": -1, "to": 42, "duration_us": 1},
                      {"start": 1, "to": 0, "duration_us": 1}]:
            with self.subTest(value=value), self.assertRaises(ValueError):
                ada.usb.encode_update({"red": value})
        for update in [{}, {"redd": 42}]:
            with self.assertRaises(ValueError):
                ada.usb.encode_update(update)
        with self.assertRaises(ValueError):
            ada.unique_fields([("red", 1), ("red", 2)])

    def test_progress(self):
        key = bytes.fromhex("11000000 01000000")
        self.assertEqual(ada.usb.reply("prepare", b"\x03" + key),
                         "OK PREPARING 00000011 00000001")
        self.assertEqual(ada.usb.reply("status", b"\x03" + key + bytes([3, 1, 1])),
                         "OK PREPARING 00000011 00000001 ready=1/3 unconfirmed=1")
        final = b"\x05" + key + bytes.fromhex("04000000 020101")
        self.assertEqual(ada.usb.reply("status", final),
                         "OK UNCONFIRMED 00000011 00000001 - 4 ready=1/2 unconfirmed=1")
        for bad in [final[:-1], final + b"\0", final[:-3] + bytes([2, 2, 1]),
                    final[:-3] + bytes([2, 2, 0]), b"\x03" + key + bytes([1, 1, 0])]:
            with self.assertRaises(OSError):
                ada.usb.reply("status", bad)


class DirectTests(unittest.TestCase):
    mac = "02:02:03:04:05:07"

    def test_wire_layout(self):
        for target, prefix in [
            ({"mac": self.mac}, "02020304050700"),
            ({"group": 1}, "ffffffffffff01"),
            ({"group": 255}, "ffffffffffffff"),
            ({"all": True}, "ffffffffffff00"),
        ]:
            with self.subTest(target=target):
                data = ada.usb.encode_direct({**target, "update": {"red": 7}})
                self.assertEqual(data, bytes.fromhex(prefix + "01000700"))
                self.assertEqual(ada.usb.decode(ada.usb.encode(12, 1, data)[:-1]),
                                 (12, 1, data))

    def test_invalid_targets(self):
        for target in [{}, {"mac": self.mac, "group": 1}, {"group": 0},
                       {"mac": "FF:FF:FF:FF:FF:FF"}, {"mac": "01:00:00:00:00:01"},
                       {"group": 256}, {"group": True}, {"all": False}, {"all": 1},
                       {"all": True, "mac": self.mac}, {"all": True, "group": 1}]:
            with self.subTest(target=target), self.assertRaises(ValueError):
                ada.usb.encode_direct({**target, "update": {"red": 42}})

    def test_preview_matches_prepared_fade(self):
        command = ada.usb.encode_direct({"mac": self.mac, "update": ada.FADE})
        self.assertEqual(len(command), 63)
        self.assertEqual(command[7:], ada.fade_cue(self.mac)[7:])
        self.assertEqual(command[7:18], bytes.fromhex("ff0f 0001 0000 20a10700 00"))
        self.assertEqual(ada.FADE["brightness"]["to"], 65535)
        self.assertEqual(ada.FADE["temperature"]["to"], 3000)

    @patch.object(ada.time, "sleep")
    def test_manual_followups(self, sleep):
        for command, update in [("cut", ada.OFF), ("to", ada.SHORTEN)]:
            with patch.object(ada, "request", return_value="OK SENT") as send:
                self.assertEqual(ada.manual(1, command, self.mac), "OK SENT")
                self.assertEqual(send.call_count, 2)
                for call, expected in zip(send.call_args_list, [ada.FADE, update]):
                    self.assertEqual(call.args, (1, "direct"))
                    self.assertEqual(call.kwargs["payload"], ada.usb.encode_direct(
                        {"mac": self.mac, "update": expected}))
            sleep.assert_called_once_with(0.150)
            sleep.reset_mock()

    @patch.object(ada.time, "sleep")
    def test_no_retry_or_followup_after_failure(self, sleep):
        with patch.object(ada, "request", return_value="ERR SEND") as send:
            self.assertEqual(ada.manual(1, "to", self.mac), "ERR SEND")
            self.assertEqual(send.call_count, 1)
        sleep.assert_not_called()

    def test_failed_direct_preserves_go_key(self):
        from contextlib import nullcontext
        commands = ["ping", "prepare fade", "fade", "go", "quit"]
        replies = ["OK PONG " + self.mac, "OK PREPARING 00000011 00000001",
                   "ERR SEND", "OK BROADCAST"]
        with patch("sys.argv", ["ada.py", "port"]), \
                patch.object(ada, "console", return_value=nullcontext(1)), \
                patch.object(ada, "handshake"), patch("builtins.input", side_effect=commands), \
                patch.object(ada, "request", side_effect=replies) as send, \
                redirect_stdout(io.StringIO()):
            ada.main()
        self.assertEqual([call.args[1] for call in send.call_args_list],
                         ["ping", "prepare", "direct", "go 00000011 00000001"])

    def test_broadcast_shortcut_uses_explicit_broadcast(self):
        with patch.object(ada, "request", return_value="OK BROADCAST") as send:
            self.assertEqual(ada.manual(1, "fade all", None), "OK BROADCAST")
            self.assertEqual(send.call_args.kwargs["payload"][:7], bytes([255] * 6 + [0]))


class TxTraceTests(unittest.TestCase):
    def test_wire_and_non_overlapping_durations(self):
        data = bytes.fromhex("02 02 22 34 12 02 01 02 03 04 05 "
                             "01000000 0a000000 0c940000 66940000 f4010000")
        row = bench_tx.decode(data)
        self.assertEqual(row["mac"], "02:01:02:03:04:05")
        self.assertEqual(row["packet"], 0x1234)
        self.assertEqual(row["result"], "failed")
        self.assertEqual(row["callback_us"], 37900)
        self.assertEqual(row["resume_us"], 100)
        self.assertEqual(row["total_us"], 38500)

    def test_early_callback_and_timeout(self):
        for result, callback, resume in [(0, 3, 3), (3, 0, None), (1, 0, None)]:
            data = bench_tx.RECORD.pack(2, result, 34, 1, bytes(6), 0, 5, callback, 1, 0)
            row = bench_tx.decode(data)
            self.assertEqual(row["resume_us"], resume)
            self.assertEqual(row["callback_us"], callback or None)

    @patch.object(ada.time, "sleep")
    def test_overflow_rejects_partial_results(self, _sleep):
        replies = ["OK PREPARING 00000001 00000002", "OK READY 00000001 00000002 2000 1"]
        with patch.object(ada, "request", side_effect=replies) as request, \
                patch.object(ada, "exchange", side_effect=[bytes(1), bytes([0, 64, 1, 0, 0, 0])]):
            with self.assertRaisesRegex(OSError, "1 dropped"):
                bench_tx.capture(1, b"cue")
        self.assertEqual([call.args[1] for call in request.call_args_list], ["prepare", "status"])

    def test_prepare_timeout_stops_trace_without_retry(self):
        with patch.object(ada, "request", side_effect=TimeoutError) as request, \
                patch.object(ada, "exchange", side_effect=[bytes(1), bytes(6)]) as exchange:
            with self.assertRaises(TimeoutError):
                bench_tx.capture(1, b"cue")
        request.assert_called_once()
        self.assertEqual([call.args[2] for call in exchange.call_args_list], [b"\x01", b"\x02"])
