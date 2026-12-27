"""Interactive ADA probe for the native S3 USB Serial/JTAG port."""

import argparse
import fcntl
import math
import os
import random
import re
import secrets
import select
import statistics
import termios
import time
import tty
from contextlib import contextmanager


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


def request(fd, command, timeout=4.0):
    tag = b"@" + secrets.token_hex(4).encode()
    frame = tag + b" " + command.encode("ascii") + b"\n"
    deadline = time.monotonic() + timeout
    if os.write(fd, frame) != len(frame):
        raise OSError("Incomplete serial write. Reconnect and ping.")
    pending = b""
    while (remaining := deadline - time.monotonic()) > 0:
        if not select.select([fd], [], [], remaining)[0]:
            break
        chunk = os.read(fd, 512)
        if not chunk:
            raise OSError("Controller disconnected")
        *lines, pending = (pending + chunk).split(b"\n")
        if len(pending) > 4096:
            raise OSError("Unterminated serial line")
        for line in lines:
            prefix, _, result = line.rstrip(b"\r").partition(b" ")
            if prefix != tag:
                continue
            if re.fullmatch(rb"ERR [A-Z_]+", result):
                return result.decode()
            if command == "ping" and re.fullmatch(rb"OK PONG [0-9A-F]{6}", result):
                return result.decode()
            if command == "ping all" and re.fullmatch(rb"OK ALL( [0-9A-F]{6})+", result):
                return result.decode()
            if command == "prepare fade" and re.fullmatch(
                rb"OK PREPARING [0-9A-F]{8} [0-9A-F]{8}", result
            ):
                return result.decode()
            if command == "status" and (result == b"OK IDLE" or re.fullmatch(
                rb"OK (PREPARING|READY|UNCONFIRMED|FAILED) [0-9A-F]{8} [0-9A-F]{8}",
                result,
            )):
                return result.decode()
            if command.startswith("go ") and result in (
                b"OK BROADCAST", b"OK BROADCAST UNCONFIRMED"
            ):
                return result.decode()
            if command == "fade all" and result == b"OK BROADCAST":
                return result.decode()
            if command == "echo" and result == b"OK ECHO":
                return result.decode()
            if command in ("fade", "cut", "to") and result == b"OK SENT":
                return result.decode()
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

    samples.sort()
    print(f"Echo RTT (ms), n={len(samples)}")
    print(f"min {samples[0]:.3f}  median {statistics.median(samples):.3f}  "
          f"mean {statistics.fmean(samples):.3f}")
    p95 = samples[math.ceil(0.95 * count) - 1]
    p99 = samples[math.ceil(0.99 * count) - 1]
    print(f"p95 {p95:.3f}  p99 {p99:.3f}  "
          f"max {samples[-1]:.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Native USB, e.g. /dev/cu.usbmodem...")
    args = parser.parse_args()
    with console(args.port) as fd:
        print("Checking ADA USB connection...")
        handshake(fd)
        print("Ready. echo, bench, bench idle, ping, fade, cut, to, quit")
        print("Broadcast test: ping all, fade all. Check suffixes before lighting.")
        print("Cue: ping, prepare fade, status, go. A new ping cancels the cue.")
        print("GO broadcasts even without a confirmed ACK. Check status first.")
        selected = None
        key = None
        while True:
            command = input("ada> ").strip()
            if command == "quit":
                return
            if command in ("bench", "bench idle"):
                benchmark(fd, idle=command == "bench idle")
                continue
            if command not in ("echo", "ping", "ping all", "fade", "cut", "to",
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
                print("Run prepare fade first")
                continue
            result = request(fd, f"go {key}" if command == "go" else command)
            print(f"{result}  {(time.monotonic() - start) * 1000:.1f} ms")
            if result == "ERR RADIO_FAULT":
                key = None
                selected = None
                print("GO may have fired. Do not retry. Reset the S3 and reconnect.")
                continue
            if result == "ERR BUSY":
                continue
            if command == "prepare fade" and result.startswith("OK PREPARING "):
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
