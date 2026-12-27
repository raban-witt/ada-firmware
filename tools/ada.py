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


def load_cue(path):
    with open(os.path.expanduser(path), encoding="utf-8") as file:
        return usb.encode_cue(json.load(file, object_pairs_hook=unique_fields))


def request(fd, command, timeout=4.0, *, payload=b""):
    name = command
    if command.startswith("go "):
        _, session, cue = command.split()
        name = "go"
        payload = struct.pack("<II", int(session, 16), int(cue, 16))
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
                return usb.reply(name, response[2])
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


def measure_prepare(fd):
    result = request(fd, "prepare fade")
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
    _, state, _, _, latency, attempts = fields
    return state, None if latency == "-" else int(latency), int(attempts)


def benchmark_prepare(fd, warmup=10, count=500):
    if request(fd, "status") != "OK IDLE":
        print("Controller not idle. A new ping cancels the current cue.")
        return

    print(f"{warmup} warm-ups, then {count} sequential prepares. No GO.")
    for i in range(warmup):
        state, _, _ = measure_prepare(fd)
        if state != "READY":
            raise OSError(f"Warm-up {i + 1}: {state}")

    samples = []
    outcomes = Counter()
    attempts = Counter()
    for _ in range(count):
        state, latency_us, sends = measure_prepare(fd)
        outcomes[state] += 1
        attempts[sends] += 1
        if state == "READY":
            samples.append(latency_us / 1000)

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
        print("Broadcast test: ping all, fade all. Check MACs before lighting.")
        print("Cue: prepare FILE.json or prepare fade after ping, then status and go.")
        print("Final status includes latency (us), attempts and multi-receiver progress.")
        print("GO broadcasts even without a confirmed ACK. Check status first.")
        selected = None
        key = None
        while True:
            command = input("ada> ").strip()
            if command == "quit":
                return
            if command == "bench prepare":
                if selected != "ping" or key is not None:
                    print("Run ping first and check the receiver MAC.")
                    continue
                benchmark_prepare(fd)
                selected = None
                continue
            if command in ("bench", "bench idle"):
                benchmark(fd, idle=command == "bench idle")
                continue
            payload = b""
            if command.startswith("prepare ") and command != "prepare fade":
                try:
                    payload = load_cue(command.split(maxsplit=1)[1])
                except (ValueError, OSError) as error:
                    print(f"Invalid cue: {error}. Nothing sent. Previous cue unchanged.")
                    continue
                command = "prepare"
            if command not in ("prepare", "echo", "ping", "ping all", "fade", "cut", "to",
                               "fade all", "prepare fade", "status", "go"):
                print("Unknown command")
                continue
            if command in ("fade", "cut", "to", "prepare fade") and selected != "ping":
                print("Run ping first")
                continue
            if command == "fade all" and selected != "ping all":
                print("Run ping all first")
                continue
            start = time.monotonic()
            if command == "go" and key is None:
                print("Run prepare first")
                continue
            result = request(fd, f"go {key}" if command == "go" else command, payload=payload)
            print(f"{result}  {(time.monotonic() - start) * 1000:.1f} ms")
            if result == "ERR RADIO_FAULT":
                key = None
                selected = None
                print("GO may have fired. Do not retry. Reset the S3 and reconnect.")
                continue
            if result == "ERR BUSY":
                continue
            if command in ("prepare", "prepare fade") and result.startswith("OK PREPARING "):
                key = result.removeprefix("OK PREPARING ")
            elif command == "go" and result != "ERR COOLDOWN":
                key = None
                if result.endswith(" UNCONFIRMED"):
                    print("Warning: GO sent without a confirmed Prepare.")
            elif command in ("ping", "ping all"):
                key = None
                selected = command if result.startswith("OK ") else None
                if selected == "ping all":
                    print("fade all reaches ALL active receivers, even silent ones.")
            elif result in ("ERR SEND", "ERR NO_TARGET"):
                key = None
                selected = None


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError):
        print()
    except (OSError, termios.error) as error:
        raise SystemExit(str(error))
