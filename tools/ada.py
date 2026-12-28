"""Interactive ADA probe for the native S3 USB Serial/JTAG port."""

import argparse
from collections import Counter
import fcntl
import json
import math
import os
import random
import struct
import secrets
import select
import statistics
import termios
import time
import tty
from contextlib import contextmanager
from dataclasses import dataclass
from typing import Optional


if __package__:
    from . import ada_usb as usb
else:
    import ada_usb as usb


@contextmanager
def console(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        fcntl.ioctl(fd, termios.TIOCEXCL)
        saved = termios.tcgetattr(fd)
        try:
            tty.setraw(fd, termios.TCSANOW)
            mode = termios.tcgetattr(fd)
            mode[2] |= termios.CLOCAL | termios.CREAD
            mode[2] &= ~getattr(termios, "CRTSCTS", 0)
            # Nominal line coding only. USB Serial/JTAG has no UART divider.
            mode[4] = mode[5] = termios.B115200
            termios.tcsetattr(fd, termios.TCSAFLUSH, mode)
            yield fd
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, saved)
    finally:
        os.close(fd)


def unique_fields(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Duplicate JSON field")
    return result


def load_json(path):
    with open(os.path.expanduser(path), encoding="utf-8") as file:
        return json.load(file, object_pairs_hook=unique_fields)


def request(fd, command, timeout=4.0, *, payload=b""):
    name = command
    if command.startswith("go "):
        _, session, cue = command.split()
        name = "go"
        payload = struct.pack("<II", int(session, 16), int(cue, 16))
    result = usb.reply(name, exchange(fd, name, payload, timeout))
    if name == "direct" and result == "OK SENT" and payload.startswith(usb.BROADCAST):
        return "OK BROADCAST"
    return result


def exchange(fd, name, payload, timeout=4.0):
    opcode = usb.COMMANDS[name]
    tag = secrets.randbits(32)
    frame = memoryview(usb.encode(opcode, tag, payload))
    deadline = time.monotonic() + timeout
    while frame:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([], [fd], [], remaining)[1]:
            raise TimeoutError("USB write timed out. Reconnect and ping.")
        try:
            written = os.write(fd, frame)
        except BlockingIOError:
            continue
        if not written:
            raise OSError("Controller disconnected")
        frame = frame[written:]

    pending = bytearray()
    while (remaining := deadline - time.monotonic()) > 0:
        if not select.select([fd], [], [], remaining)[0]:
            break
        try:
            chunk = os.read(fd, 512)
        except BlockingIOError:
            continue
        if not chunk:
            raise OSError("Controller disconnected")
        for byte in chunk:
            if byte:
                if len(pending) <= usb.MAX_ENCODED:
                    pending.append(byte)
                continue
            response = usb.decode(pending)
            pending.clear()
            if response and response[:2] == (opcode | 0x80, tag):
                return response[2]
    raise TimeoutError("No matching reply. Outcome unknown. No retry.")


def handshake(fd):
    # Only the initial local echo may be retried. Each gets a fresh tag.
    for _ in range(6):
        try:
            result = request(fd, "echo", timeout=0.5)
        except TimeoutError:
            continue
        if result == "OK ECHO":
            return
        raise OSError(f"Unexpected handshake reply: {result}")
    raise TimeoutError("No ADA echo. Check the native USB port and firmware.")


def benchmark(fd, idle=False):
    warmup, count = 10, 100 if idle else 1000
    total = warmup + count
    mode = "with 100-1000 ms gaps (~55 s)" if idle else "back-to-back"
    print(f"{warmup} warm-ups, then {count} echoes {mode}...")
    samples = []
    for i in range(total):
        if idle and i >= warmup:
            time.sleep(random.uniform(0.1, 1.0))
        start = time.monotonic_ns()
        try:
            result = request(fd, "echo")
        except OSError as error:
            raise OSError(f"Echo {i + 1}/{total} failed. {error}") from error
        elapsed = (time.monotonic_ns() - start) / 1_000_000
        if result != "OK ECHO":
            raise OSError(f"Echo {i + 1}/{total} returned {result}")
        if i >= warmup:
            samples.append(elapsed)

    print_stats("Echo RTT", samples)


def print_stats(label, samples):
    samples.sort()
    count = len(samples)
    print(f"{label} (ms), n={count}")
    print(f"min {samples[0]:.3f}  median {statistics.median(samples):.3f}  "
          f"mean {statistics.fmean(samples):.3f}")
    p95 = samples[math.ceil(0.95 * count) - 1]
    p99 = samples[math.ceil(0.99 * count) - 1]
    print(f"p95 {p95:.3f}  p99 {p99:.3f}  "
          f"max {samples[-1]:.3f}")


OFF = dict(red=0, green=0, blue=0, white=0, temperature=3000, brightness=65535)
FADE = {name: {"from": 256 if name == "red" else value, "to": value,
               "duration_us": 500_000} for name, value in OFF.items()}
SHORTEN = {name: {"to": value, "duration_us": 150_000} for name, value in OFF.items()}


def fade_cue(mac):
    return usb.encode_cue([{"mac": mac, "update": FADE}])


def manual(fd, command, mac):
    target = {"all": True} if command == "fade all" else {"mac": mac}
    first = usb.encode_direct({**target, "update": FADE})
    result = request(fd, "direct", payload=first)
    if command not in ("cut", "to") or result != "OK SENT":
        return result
    follow_up = OFF if command == "cut" else SHORTEN
    payload = usb.encode_direct({**target, "update": follow_up})
    time.sleep(0.150)
    return request(fd, "direct", payload=payload)


@dataclass(frozen=True)
class PrepareResult:
    session_id: int
    cue_id: int
    state: str
    latency_us: Optional[int]
    attempts: int


def measure_prepare(fd, payload) -> PrepareResult:
    result = request(fd, "prepare", payload=payload)
    if not result.startswith("OK PREPARING "):
        raise OSError(f"Prepare failed: {result}")
    key = result.removeprefix("OK PREPARING ")
    deadline = time.monotonic() + 4
    while True:
        # Keep USB traffic low. The S3 timestamps the ACK independently.
        time.sleep(0.005)
        status = request(fd, "status")
        if status != result:
            break
        if time.monotonic() >= deadline:
            raise TimeoutError(f"Prepare {key} still pending. No retry.")

    fields = status.split()
    if len(fields) != 6 or " ".join(fields[2:4]) != key:
        raise OSError(f"Unexpected status for {key}: {status}")
    _, state, session, cue, latency, attempts = fields
    return PrepareResult(int(session, 16), int(cue, 16), state,
                         None if latency == "-" else int(latency), int(attempts))


def benchmark_prepare(fd, mac, warmup=10, count=500):
    if request(fd, "status") != "OK IDLE":
        print("Controller not idle. A new ping cancels the current cue.")
        return

    payload = fade_cue(mac)
    print(f"{warmup} warm-ups, then {count} sequential prepares. No GO.")
    for i in range(warmup):
        state = measure_prepare(fd, payload).state
        if state != "READY":
            raise OSError(f"Warm-up {i + 1}: {state}")

    samples = []
    outcomes = Counter()
    attempts = Counter()
    for _ in range(count):
        result = measure_prepare(fd, payload)
        outcomes[result.state] += 1
        attempts[result.attempts] += 1
        if result.state == "READY":
            samples.append(result.latency_us / 1000)

    print(f"READY {len(samples)}/{count} ({len(samples) / count:.1%})  "
          f"UNCONFIRMED {outcomes['UNCONFIRMED']}  FAILED {outcomes['FAILED']}")
    if samples:
        print_stats("S3 first attempt to ACK incl. retries", samples)
    retries = sum((n - 1) * total for n, total in attempts.items())
    print(f"Attempts per Prepare (all outcomes), retries={retries}")
    for n, total in sorted(attempts.items()):
        print(f"  {n}: {total} ({total / count:.1%})")
    print("Run ping to clear the controller cue before continuing.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Native USB, e.g. /dev/cu.usbmodem...")
    args = parser.parse_args()
    with console(args.port) as fd:
        print("Checking ADA USB connection...")
        handshake(fd)
        print("Ready. echo, bench, bench idle, bench prepare, ping, fade, cut, to, quit")
        print("Direct: direct FILE.json. Broadcast test: ping all, fade all.")
        print("Cue: prepare FILE.json or prepare fade after ping, then status and go.")
        print("Final status includes latency (us), attempts and multi-receiver progress.")
        print("GO broadcasts even without a confirmed ACK. Check status first.")
        mac = None
        all_selected = False
        key = None
        while True:
            command = input("ada> ").strip()
            if command == "quit":
                return
            if command == "bench prepare":
                if mac is None or key is not None:
                    print("Run ping first and check the receiver MAC.")
                    continue
                benchmark_prepare(fd, mac)
                mac = None
                continue
            if command in ("bench", "bench idle"):
                benchmark(fd, idle=command == "bench idle")
                continue
            payload = b""
            if command in ("fade", "cut", "to", "prepare fade") and mac is None:
                print("Run ping first")
                continue
            if command == "fade all" and not all_selected:
                print("Run ping all first")
                continue
            if command == "prepare fade":
                command, payload = "prepare", fade_cue(mac)
            elif command.startswith(("prepare ", "direct ")):
                command, path = command.split(maxsplit=1)
                try:
                    document = load_json(path)
                    encode = usb.encode_direct if command == "direct" else usb.encode_cue
                    payload = encode(document)
                except (ValueError, OSError) as error:
                    print(f"Invalid {command}: {error}. Nothing sent. Previous cue unchanged.")
                    continue
            elif command not in ("echo", "ping", "ping all", "fade", "cut", "to",
                                 "fade all", "status", "go"):
                print("Unknown command")
                continue
            if command == "go" and key is None:
                print("Run prepare first")
                continue
            start = time.monotonic()
            if command in ("fade", "fade all", "cut", "to"):
                result = manual(fd, command, mac)
            else:
                name = f"go {key}" if command == "go" else command
                result = request(fd, name, payload=payload)
            print(f"{result}  {(time.monotonic() - start) * 1000:.1f} ms")
            if result == "ERR RADIO_FAULT":
                key = None
                mac = None
                all_selected = False
                print("Radio fault. Outcome unknown. Reset the S3 and reconnect.")
                continue
            if result == "ERR BUSY":
                continue
            if command == "prepare" and result.startswith("OK PREPARING "):
                key = result.removeprefix("OK PREPARING ")
            elif command == "go":
                key = None
                if result.endswith(" UNCONFIRMED"):
                    print("Warning: GO sent without a confirmed Prepare.")
            elif command in ("ping", "ping all"):
                key = None
                mac = result.split()[2] if result.startswith("OK PONG ") else None
                all_selected = result.startswith("OK ALL ")
                if all_selected:
                    print("fade all reaches ALL active receivers, even silent ones.")


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError):
        print()
    except (OSError, termios.error) as error:
        raise SystemExit(str(error))
