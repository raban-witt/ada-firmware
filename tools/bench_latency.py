"""Measure host RTT for GO and Direct with one real and five absent receivers."""

import argparse
import csv
from datetime import datetime
import time

if __package__:
    from . import ada
else:
    import ada

CASES = [(cmd, phase) for phase in ("ready", "finished", "preparing", "immediate")
         for cmd in ("go", "direct")]


def payloads(mac):
    target = dict(mac=mac, update=ada.OFF)
    absent = [dict(mac=f"02:00:00:00:00:{i:02X}", update=ada.OFF) for i in range(1, 6)]
    return (ada.usb.encode_cue([target]), ada.usb.encode_cue([target, *absent]),
            ada.usb.encode_direct(target))


def expect(actual, expected):
    if actual != expected:
        raise OSError(f"Expected {expected}, got {actual}")


def status(fd, key):
    reply = ada.request(fd, "status")
    fields = reply.split()
    if fields[:1] != ["OK"] or " ".join(fields[2:4]) != key:
        raise OSError(f"Unexpected status for {key}: {reply}")
    return reply


def finish(fd, key, single=False):
    deadline = time.monotonic() + 4
    last_pending = None
    while True:
        sent = time.monotonic()
        reply = status(fd, key)
        received = time.monotonic()
        if not reply.startswith("OK PREPARING "):
            if single:
                if not reply.startswith("OK READY "):
                    raise OSError(reply)
            elif not (reply.startswith("OK UNCONFIRMED ") and
                      reply.endswith(" ready=1/6 unconfirmed=5")):
                raise OSError(reply)
            return reply, last_pending, received
        if received >= deadline:
            raise TimeoutError(reply)
        last_pending = sent
        time.sleep(0.002)


def sample(fd, command, phase, data):
    single, multi, direct = data
    start = time.monotonic()
    before = ada.request(fd, "prepare", payload=single if phase == "ready" else multi)
    accepted = time.monotonic()
    if not before.startswith("OK PREPARING ") or len(before.split()) != 4:
        raise OSError(before)
    key = before.removeprefix("OK PREPARING ")
    lower = upper = None
    if phase in ("ready", "finished"):
        # Avoid waking the USB loop during most of the three 50 ms ACK windows.
        if phase == "finished":
            time.sleep(0.140)
        before, pending, done = finish(fd, key, phase == "ready")
        lower = (pending - start) * 1000 if pending is not None else None
        upper = (done - start) * 1000
    elif phase == "preparing":
        before = status(fd, key)
        if not before.startswith("OK PREPARING "):
            raise OSError(f"Missed preparing phase: {before}")
    # Immediate sends the command without any intervening USB request.
    name, payload = (f"go {key}", b"") if command == "go" else ("direct", direct)
    sent = time.monotonic()
    result = ada.request(fd, name, payload=payload)
    elapsed = time.monotonic() - sent

    if command == "go":
        expect(result, "OK BROADCAST" if phase == "ready" else "OK BROADCAST UNCONFIRMED")
        after = ada.request(fd, "status")
        expect(after, "OK IDLE")
    else:
        expect(result, "OK SENT")
        # Never issue GO to clear a Direct sample. Check the original cue.
        after, _, _ = finish(fd, key, phase == "ready")
        if phase in ("ready", "finished"):
            expect(after, before)
    return dict(command=command, phase=phase, before=before, result=result, after=after,
                prepare_reply_ms=(accepted - start) * 1000,
                last_pending_request_ms=lower, terminal_reply_ms=upper,
                command_delay_ms=(sent - accepted) * 1000, rtt_ms=elapsed * 1000)


def benchmark(fd, mac, count, output):
    data = payloads(mac)
    ada.handshake(fd)
    expect(ada.request(fd, "status"), "OK IDLE")
    pong = "OK PONG " + mac
    expect(ada.request(fd, "ping"), pong)
    rows = []
    writer = None
    for i in range(count):
        offset = i % len(CASES)
        for command, phase in CASES[offset:] + CASES[:offset]:
            row = dict(run=i + 1, **sample(fd, command, phase, data))
            if writer is None:
                writer = csv.DictWriter(output, fieldnames=list(row))
                writer.writeheader()
            writer.writerow(row)
            output.flush()
            rows.append(row)
            print(f"{i+1:3} {command:6} {phase:10} {row['rtt_ms']:8.3f} ms", flush=True)
    expect(ada.request(fd, "ping"), pong)
    expect(ada.request(fd, "status"), "OK IDLE")
    ada.print_stats("Prepare to UNCONFIRMED incl. polling",
                    [r["terminal_reply_ms"] for r in rows if r["phase"] == "finished"])
    for command, phase in CASES:
        ada.print_stats(f"{command} {phase} RTT",
                        [r["rtt_ms"] for r in rows
                         if (r["command"], r["phase"]) == (command, phase)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--mac", default="10:00:3B:DB:82:C9")
    parser.add_argument("-n", type=int, default=10, help="samples per command and phase")
    parser.add_argument("--csv", default=datetime.now().strftime("/tmp/ada-latency-%Y%m%d-%H%M%S.csv"))
    args = parser.parse_args()
    if args.n < 1:
        parser.error("Expected a positive run count")
    print("Sends OFF updates and broadcast GO. No automatic retries of USB commands.")
    print("CSV:", args.csv, flush=True)
    with open(args.csv, "x", newline="") as output, ada.console(args.port) as fd:
        benchmark(fd, args.mac.upper(), args.n, output)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"Stopped: {error}. Check status before continuing.")
