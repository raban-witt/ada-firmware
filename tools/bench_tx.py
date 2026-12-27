"""Measure one reachable and five intentionally absent unicast targets. No GO."""

import argparse
import csv
from collections import defaultdict
import statistics
import struct
import time

if __package__:
    from . import ada
else:
    import ada

RECORD = struct.Struct("<BBBH6s5I")
OPERATIONS = ("add", "remove", "send")
RESULTS = ("ok", "rejected", "failed", "timeout")


def trace(fd, payload, size):
    response = ada.exchange(fd, "tx trace", payload)
    if len(response) != size + 1 or response[0] != 0:
        raise OSError(f"Unexpected trace reply {response.hex()}. Check S3 firmware.")
    return response[1:]


def decode(data):
    op, result, cmd, packet, mac, start, api, callback, wait, post = RECORD.unpack(data)
    if op >= len(OPERATIONS) or result >= len(RESULTS) or (op != 2 and result > 1):
        raise OSError("Invalid trace event")
    has_callback = op == 2 and result in (0, 2)
    if has_callback and callback > api + wait:
        raise OSError("Callback after task resume")
    return dict(operation=OPERATIONS[op], result=RESULTS[result], mac=mac.hex(":").upper(),
                command=cmd if op == 2 else None, packet=packet if op == 2 else None,
                start_us=start, api_us=api, callback_us=callback if has_callback else None,
                wait_us=wait, resume_us=api + wait - callback if has_callback else None,
                post_us=post, total_us=api + wait + post)


def capture(fd, payload):
    trace(fd, b"\x01", 0)
    try:
        reply = ada.request(fd, "prepare", payload=payload)
        if not reply.startswith("OK PREPARING "):
            raise OSError(reply)
        key = reply.split()[2:4]
        # Leave the normal six-target run undisturbed. Poll only if still busy.
        time.sleep(1)
        deadline = time.monotonic() + 5
        while True:
            status = ada.request(fd, "status")
            fields = status.split()
            if fields[2:4] != key or fields[0] != "OK":
                raise OSError(f"Unexpected cue status {status}")
            if fields[1] != "PREPARING":
                break
            if time.monotonic() >= deadline:
                raise TimeoutError(status)
            time.sleep(0.1)
    finally:
        count, dropped = struct.unpack("<BI", trace(fd, b"\x02", 5))
    if dropped or not count:
        raise OSError(f"Incomplete capture, {count} events, {dropped} dropped")
    rows = [decode(trace(fd, bytes([3, i]), RECORD.size)) for i in range(count)]
    return status, rows


def summary(rows):
    groups = defaultdict(list)
    for row in rows:
        groups[row["operation"], row["result"]].append(row)
    for (op, result), events in sorted(groups.items()):
        print(f"{op} {result} n={len(events)}   median / max (us)")
        for field in ("api_us", "callback_us", "wait_us", "resume_us", "post_us", "total_us"):
            if op != "send" and field != "api_us":
                continue
            values = [e[field] for e in events if e[field] is not None]
            if values:
                print(f"  {field:12} {statistics.median(values):9.1f} / {max(values)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--mac", default="10:00:3B:DB:82:C9")
    parser.add_argument("-n", type=int, default=5)
    parser.add_argument("--csv", type=argparse.FileType("x"))
    args = parser.parse_args()
    if args.n < 1:
        parser.error("Expected a positive run count")
    addresses = [args.mac] + [f"02:00:00:00:00:{i:02X}" for i in range(1, 6)]
    payload = ada.usb.encode_cue([dict(mac=mac, update=ada.OFF) for mac in addresses])
    print("Preparing OFF only. No GO.", flush=True)
    rows = []
    writer = None
    with ada.console(args.port) as fd:
        ada.handshake(fd)
        if ada.request(fd, "status") != "OK IDLE":
            raise OSError("Controller not idle. Check status and ping to clear the cue.")
        pong = ada.request(fd, "ping")
        if pong != "OK PONG " + args.mac.upper():
            raise OSError(f"Unexpected discovery result {pong}")
        for run in range(1, args.n + 1):
            status, events = capture(fd, payload)
            print(run, status, flush=True)
            rows.extend(events)
            if args.csv:
                if writer is None:
                    writer = csv.DictWriter(args.csv, ["run", *events[0]])
                    writer.writeheader()
                writer.writerows(dict(run=run, **row) for row in events)
                args.csv.flush()
            if not status.endswith(" ready=1/6 unconfirmed=5") or not status.startswith("OK UNCONFIRMED "):
                print("Unexpected outcome. Stopping after this sample.")
                break
        cleared = ada.request(fd, "ping")
        if cleared != pong:
            print("Check controller status after final ping:", cleared)
    summary(rows)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"Stopped. {error} Check status before continuing.") from error
