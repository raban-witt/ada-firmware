"""Measure GO delivery and engine application for one Athom receiver. OFF only."""

import argparse
import csv
import json
from http.client import HTTPException
from pathlib import Path
import sys
import time

if __package__:
    from . import ada, bench_latency as latency, bench_prepare as prepare
else:
    import ada
    import bench_latency as latency
    import bench_prepare as prepare

PHASES = ("ready", "immediate", "preparing")
COUNTERS = ("received", "queue_dropped", "rejected", "unknown", "duplicates",
            "output_full", "submitted", "applied", "repeated_applications")
TIMINGS = {"processing": "submitted", "application": "applied"}
CONFIRMED = "OK BROADCAST"
UNCONFIRMED = "OK BROADCAST UNCONFIRMED"


def go_stats(snapshot):
    try:
        go = snapshot["go"]
        values = [go[k] for k in COUNTERS]
        for name in TIMINGS:
            values.extend(go[name][k] for k in ("count", "total_us", "max_us"))
    except (KeyError, TypeError) as error:
        raise ValueError("Missing or invalid GO stats. Check receiver firmware.") from error
    if any(type(v) is not int or v < 0 for v in values):
        raise ValueError("Invalid GO counter")
    return go


def compare(before, after, phase, count, sent):
    a, b = go_stats(before), go_stats(after)
    delta = {k: b[k] - a[k] for k in COUNTERS}
    if min(delta.values()) < 0:
        raise ValueError("GO counter decreased (restart or wrap)")
    if delta["received"] > 2 * sent:
        raise ValueError("More GO packets than scheduled")
    if delta["received"] != sum(delta[k] for k in
            ("queue_dropped", "rejected", "unknown", "duplicates", "output_full", "submitted")):
        raise ValueError("GO counters do not balance")
    if delta["repeated_applications"] > delta["applied"]:
        raise ValueError("Invalid repeated application count")
    for name, counter in TIMINGS.items():
        start, end = a[name], b[name]
        n = end["count"] - start["count"]
        total = end["total_us"] - start["total_us"]
        if (n != delta[counter] or total < 0 or (not n and total)
                or end["max_us"] < start["max_us"]):
            raise ValueError(f"Inconsistent GO {name} timing")
        delta[name] = dict(count=n, total_us=total, max_since_boot_us=end["max_us"])
    # The Athom receives only its own addressed Prepare, at most three times.
    prep = prepare.compare_stats(before, after, count * 3)
    if prep["stored"] > count or (phase == "ready" and prep["stored"] < sent):
        raise ValueError("Unexpected Prepare totals. Check the maintenance AP and MAC.")
    unique = delta["applied"] - delta["repeated_applications"]
    issues = [k for k in ("queue_dropped", "rejected", "unknown", "output_full",
                           "repeated_applications") if delta[k]]
    if delta["submitted"] != delta["applied"]:
        issues.append("submitted != applied")
    if unique != sent:
        issues.append("unique applications != GO commands")
    if delta["duplicates"] > sent:
        issues.append("excess duplicates")
    if count != sent:
        issues.append("skipped unconfirmed Prepare")
    return dict(prepare=prep, go=delta, sent=sent, skipped=count - sent,
                unique_applications=unique, issues=issues)


def sample(fd, phase, payload, previous):
    reply = ada.request(fd, "prepare", payload=payload)
    fields = reply.split()
    if len(fields) != 4 or fields[:2] != ["OK", "PREPARING"]:
        raise OSError(f"Unexpected Prepare reply: {reply}")
    key = " ".join(fields[2:])
    session, cue = (int(value, 16) for value in fields[2:])
    if not session or not cue:
        raise OSError(f"Invalid key: {key}")
    if previous and (session, cue) != (previous[0], previous[1] + 1):
        raise OSError(f"Unexpected cue sequence: {key}")
    if phase == "ready":
        deadline = time.monotonic() + 4
        while True:
            time.sleep(0.005)
            reply = latency.status(fd, key)
            if reply.startswith("OK READY "):
                break
            if reply.startswith("OK UNCONFIRMED "):
                return (session, cue), reply, "SKIPPED", None
            if not reply.startswith("OK PREPARING ") or time.monotonic() >= deadline:
                raise OSError(f"Cannot confirm cue: {reply}")
    elif phase == "preparing":
        reply = latency.status(fd, key)
        if not reply.startswith("OK PREPARING ") or "/6 " not in reply:
            raise OSError(f"Missed multi-receiver Prepare: {reply}")

    # Immediate uses only the Prepare reply. The ACK may arrive before GO.
    start = time.monotonic()
    result = ada.request(fd, f"go {key}")
    elapsed = (time.monotonic() - start) * 1000
    if phase == "ready":
        latency.expect(result, CONFIRMED)
    elif phase == "preparing":
        latency.expect(result, UNCONFIRMED)
    elif result not in (CONFIRMED, UNCONFIRMED):
        raise OSError(f"Unexpected GO reply: {result}")
    latency.expect(ada.request(fd, "status"), "OK IDLE")
    return (session, cue), reply, result, elapsed


def report(phase, summary, times):
    go, sent = summary["go"], summary["sent"]
    print(f"{phase}: GO commands {sent}, skipped {summary['skipped']}, "
          f"stored prepares {summary['prepare']['stored']}")
    print(f"  RX {go['received']}/{2 * sent} planned broadcasts, "
          f"submitted {go['submitted']}, applied {go['applied']}, "
          f"repeated {go['repeated_applications']}")
    if sent:
        unique = summary["unique_applications"]
        print(f"  Unique applications {unique}/{sent} ({unique / sent:.2%})")
    # In a clean, isolated run the consumed copy accounts for one extra RX.
    # We cannot identify which copy arrived first or rescued a missing packet.
    if not summary["issues"]:
        both = go["duplicates"]
        print(f"  Estimated copies per cue: one {sent - both}, both {both}")
    for k in ("duplicates", "unknown", "rejected", "queue_dropped", "output_full"):
        print(f"  {k}: {go[k]}")
    for name in TIMINGS:
        timing = go[name]
        if timing["count"]:
            print(f"  RX to {name} (us): mean {timing['total_us']/timing['count']:.1f}, "
                  f"max since boot {timing['max_since_boot_us']}")
    if times:
        ada.print_stats("GO RTT", times)
    print("  Findings:", ", ".join(summary["issues"]) or "none", flush=True)


def run(fd, args, csv_file, meta):
    single, multi, _ = latency.payloads(args.mac)
    ada.handshake(fd)
    latency.expect(ada.request(fd, "status"), "OK IDLE")
    pong = "OK PONG " + args.mac
    latency.expect(ada.request(fd, "ping"), pong)
    writer = csv.writer(csv_file)
    writer.writerow(["phase", "index", "session_id", "cue_id", "before", "result", "rtt_ms"])
    previous = None
    for phase in PHASES:
        payload = multi if phase == "preparing" else single
        block = meta["phases"][phase] = {}
        before = block["before"] = prepare.read_stats(args.base, begin_rssi=True)
        go_stats(before)
        times = []
        print(f"{phase}: {args.n} cues", flush=True)
        for i in range(1, args.n + 1):
            previous, state, result, elapsed = sample(fd, phase, payload, previous)
            writer.writerow([phase, i, *previous, state, result, elapsed])
            csv_file.flush()
            if elapsed is not None:
                times.append(elapsed)
            if i % 100 == 0:
                print(f"  {i}/{args.n}", flush=True)
            if i < args.n:
                time.sleep(args.gap_ms / 1000)
        # Allow the receiver's bounded ACK wait and output queue to drain.
        time.sleep(1.2)
        after = block["after"] = prepare.final_snapshot(args.base)
        block["summary"] = compare(before, after, phase, args.n, len(times))
        report(phase, block["summary"], times)
        if result == "SKIPPED":
            latency.expect(ada.request(fd, "ping"), pong)
    meta["complete"] = True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--mac", default="10:00:3B:DB:82:C9", type=str.upper)
    parser.add_argument("--base", default="http://192.168.4.1")
    parser.add_argument("-n", type=int, default=500, help="cues per scenario")
    parser.add_argument("--gap-ms", type=int, default=50, help="pause between cues")
    parser.add_argument("--output-dir", type=Path, default=Path("/tmp"))
    args = parser.parse_args(argv)
    if args.n < 1 or args.gap_ms < 0:
        parser.error("Expected positive count and nonnegative gap")
    directory = args.output_dir.expanduser()
    directory.mkdir(parents=True, exist_ok=True)
    stem = directory / time.strftime("ada-go-reliability-%Y%m%d-%H%M%S")
    meta = dict(mac=args.mac, count=args.n, gap_ms=args.gap_ms, complete=False, phases={})
    print(f"OFF only. Broadcast GO. Target {args.mac}. No host GO retries. Stay on the maintenance AP.")
    print(stem.with_suffix(".csv"), stem.with_suffix(".json"), flush=True)
    with stem.with_suffix(".csv").open("x", newline="") as output, \
            stem.with_suffix(".json").open("x") as info:
        try:
            with ada.console(args.port) as fd:
                run(fd, args, output, meta)
        finally:
            json.dump(meta, info, indent=2)
    if any(block["summary"]["issues"] for block in meta["phases"].values()):
        sys.exit("Completed with findings. Review the JSON summary.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, HTTPException, EOFError, KeyboardInterrupt) as exc:
        sys.exit(f"Stopped ({exc or 'interrupted'}). Check status before continuing. No GO retry.")
