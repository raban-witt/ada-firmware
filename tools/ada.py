"""Interactive ADA serial probe for macOS. Run with the S3 console port."""

import argparse
import fcntl
import os
import re
import secrets
import select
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
            if command != "ping" and result == b"OK SENT":
                return result.decode()
    raise TimeoutError("No matching reply. Outcome unknown. No retry.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="S3 console, e.g. /dev/cu.usbserial-...")
    args = parser.parse_args()
    with console(args.port) as fd:
        print("ping, fade, cut, to, quit. Check the PONG suffix before lighting.")
        selected = False
        while True:
            command = input("ada> ").strip()
            if command == "quit":
                return
            if command not in ("ping", "fade", "cut", "to"):
                print("Expected ping, fade, cut, to or quit")
                continue
            if command != "ping" and not selected:
                print("Run ping first")
                continue
            start = time.monotonic()
            result = request(fd, command)
            print(f"{result}  {(time.monotonic() - start) * 1000:.1f} ms")
            if command == "ping":
                selected = result.startswith("OK PONG ")
            elif result not in ("OK SENT", "ERR COOLDOWN"):
                selected = False


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError):
        print()
    except (OSError, termios.error) as error:
        raise SystemExit(str(error))
