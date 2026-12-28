"""One Athom receiver, OFF prepares only. No GO, warm-ups or host retries."""

import argparse
import csv
import json
import random
import sys
import time
from collections import Counter
from dataclasses import dataclass
from http.client import HTTPException
from pathlib import Path
from urllib.request import Request, urlopen

if __package__:
    from . import ada
else:
    import ada

COUNTERS = ("received", "queue_dropped", "stored", "duplicates", "rejected",
            "peer_errors", "send_errors", "ack_failed", "ack_sent")
TIMINGS = ("queue", "processing", "ack")


@dataclass(frozen=True)
class Sample:
    result: ada.PrepareResult
    started_us: int
    gap_us: int
    elapsed_us: int


def read_stats(base, *, begin_rssi=False):
    url = base.rstrip("/") + "/stats"
    request = url
    if begin_rssi:
        request = Request(url, method="POST", headers={"X-ADA-Action": "begin-rssi"})
    with urlopen(request, timeout=10) as response:
        snapshot = json.load(response, object_pairs_hook=ada.unique_fields)
    try:
        stats = snapshot["prepare"]
        values = [stats[key] for key in COUNTERS]
        rssi = stats["rssi"]
        count = rssi["count"]
        values.extend((rssi["window"], count))
        total, low, high = rssi["total_dbm"], rssi["min_dbm"], rssi["max_dbm"]
        for name in TIMINGS:
            values.extend(stats[name][key] for key in ("count", "total_us", "max_us"))
    except (KeyError, TypeError) as error:
        raise ValueError("Unexpected /stats schema") from error
    if any(type(value) is not int or value < 0 for value in values):
        raise ValueError("Invalid /stats counter")
    if (any(type(v) is not int for v in (total, low, high))
            or not -128 <= low <= high <= 127
            or not low * count <= total <= high * count
            or (count == 1 and low != high)
            or (not count and (low or high))
            or (begin_rssi and count)):
        raise ValueError("Invalid RSSI window")
    return snapshot


def compare_stats(before, after, attempts):
    start, end = before["prepare"], after["prepare"]
    delta = {key: end[key] - start[key] for key in COUNTERS}
    if min(delta.values()) < 0:
        raise ValueError("Receiver counter decreased (restart or wrap)")
    processed = delta["stored"] + delta["duplicates"] + delta["rejected"]
    if processed + delta["queue_dropped"] != delta["received"]:
        raise ValueError("Inconsistent receive totals")
    if processed != sum(delta[k] for k in ("ack_sent", "ack_failed", "peer_errors", "send_errors")):
        raise ValueError("Inconsistent response totals")
    if delta["received"] > attempts:
        raise ValueError("More packets received than attempted")
    for name in TIMINGS:
        a, b = start[name], end[name]
        count = b["count"] - a["count"]
        total = b["total_us"] - a["total_us"]
        if (count != processed or total < 0 or b["max_us"] < a["max_us"]
                or (not count and total)):
            raise ValueError(f"Inconsistent {name} timing counters")
        delta[name] = dict(count=count, total_us=total, max_since_boot_us=b["max_us"])
    rssi = end["rssi"]
    if start["rssi"]["count"] or start["rssi"]["window"] != rssi["window"]:
        raise ValueError("RSSI window changed during benchmark")
    if rssi["count"] > delta["received"]:
        raise ValueError("More RSSI samples than received packets")
    delta["rssi"] = rssi
    return delta


def summarize(samples):
    outcomes = Counter()
    histogram = Counter()
    streak = longest = 0
    for sample in samples:
        result = sample.result
        outcomes[result.state] += 1
        histogram[result.attempts] += 1
        streak = streak + 1 if result.state == "UNCONFIRMED" else 0
        longest = max(longest, streak)
    # FAILED can mean a negative response or a local fault. Exclude such cues.
    eligible = [s.result for s in samples if s.result.state != "FAILED"]
    failures = []
    for i in range(1, max([3] + list(histogram)) + 1):
        reached = [r for r in eligible if r.attempts >= i]
        failed = sum(r.attempts > i or r.state == "UNCONFIRMED" for r in reached)
        failures.append((failed, len(reached)))
    return outcomes, histogram, failures, longest


def ratio(n, total):
    return f"{n}/{total} ({n / total:.2%})" if total else "n/a"


def report(samples):
    outcomes, histogram, failures, longest = summarize(samples)
    print("READY", ratio(outcomes["READY"], len(samples)),
          " UNCONFIRMED", outcomes["UNCONFIRMED"], " FAILED", outcomes["FAILED"])
    print("Attempts per cue:", dict(sorted(histogram.items())),
          " Retries:", sum(s.result.attempts - 1 for s in samples))
    confirmed = Counter(s.result.attempts for s in samples if s.result.state == "READY")
    print("READY by successful attempt:", dict(sorted(confirmed.items())))
    print("Longest UNCONFIRMED streak:", longest)
    print("No accepted ACK, conditional on reaching attempt (FAILED excluded)")
    for i, (failed, total) in enumerate(failures, 1):
        print(f"  {i}: {ratio(failed, total)}")
    ready = [s.result for s in samples if s.result.state == "READY"]
    for title, values in [
        ("S3 to ACK incl. retries", [r.latency_us for r in ready]),
        ("S3 first attempt successes", [r.latency_us for r in ready if r.attempts == 1]),
        ("Host elapsed incl. polling, all outcomes", [s.elapsed_us for s in samples]),
    ]:
        if values:
            ada.print_stats(title, [v / 1000 for v in values])


def report_receiver(delta, attempts):
    print("Controller attempts:", attempts, " Received:", ratio(delta["received"], attempts),
          " Missing before RX counter:", attempts - delta["received"])
    rssi = delta["rssi"]
    count = rssi["count"]
    if count:
        print(f"  RSSI (dBm), n={count}/{delta['received']}: min {rssi['min_dbm']}, "
              f"mean {rssi['total_dbm']/count:.1f}, max {rssi['max_dbm']}")
    else:
        print(f"  RSSI (dBm): no samples (0/{delta['received']})")
    for key in COUNTERS[1:]:
        print(f"  {key}: {delta[key]}")
    for name in TIMINGS:
        t = delta[name]
        mean = f"{t['total_us']/t['count']:.1f}" if t["count"] else "n/a"
        print(f"  {name} (us): mean {mean}, max since boot {t['max_since_boot_us']}")


def run_benchmark(fd, payload, args, file, samples):
    writer = csv.writer(file)
    writer.writerow(["index", "session_id", "cue_id", "started_us", "gap_us",
                     "state", "attempts", "latency_us", "elapsed_us"])
    file.flush()
    rng = random.Random(args.seed)
    low, high = args.gap_ms
    origin = previous_end = None
    for index in range(1, args.n + 1):
        if index > 1 and high:
            time.sleep(rng.randint(low, high) / 1000)
        start = time.monotonic_ns()
        if origin is None:
            origin = previous_end = start
        r = ada.measure_prepare(fd, payload)
        end = time.monotonic_ns()
        sample = Sample(r, (start - origin) // 1000, (start - previous_end) // 1000,
                        (end - start) // 1000)
        previous_end = end
        writer.writerow([index, r.session_id, r.cue_id, sample.started_us, sample.gap_us,
                         r.state, r.attempts, r.latency_us, sample.elapsed_us])
        file.flush()
        samples.append(sample)
        if index > 1:
            prev = samples[-2].result
            if r.session_id != prev.session_id or r.cue_id != prev.cue_id + 1:
                raise RuntimeError(f"Unexpected session or cue at row {index}")
        if r.state == "FAILED":
            raise RuntimeError(f"FAILED at row {index}")
        if index % 100 == 0:
            print(f"{index}/{args.n}", flush=True)


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--mac", default="10:00:3B:DB:82:C9", type=str.upper)
    parser.add_argument("--base", default="http://192.168.4.1")
    parser.add_argument("-n", type=int, default=1000)
    parser.add_argument("--gap-ms", type=int, nargs="+", default=[0], help="MS or MIN MAX")
    parser.add_argument("--seed", type=int)
    parser.add_argument("--offline", action="store_true", help="prompt for manual Wi-Fi changes")
    parser.add_argument("--output-dir", type=Path, default=Path("/tmp"))
    args = parser.parse_args(argv)
    if args.n < 1:
        parser.error("Expected a positive number of prepares")
    if len(args.gap_ms) == 1:
        args.gap_ms *= 2
    if len(args.gap_ms) != 2 or not 0 <= args.gap_ms[0] <= args.gap_ms[1]:
        parser.error("Expected a nonnegative gap or ordered range")
    if args.seed is None:
        args.seed = random.randrange(2**32)
    return args


def final_snapshot(base):
    while True:
        try:
            return read_stats(base)
        except (OSError, ValueError, HTTPException) as error:
            print(f"Cannot read final /stats: {error}", file=sys.stderr)
            if not sys.stdin.isatty() or input("Enter to retry HTTP only, q to stop: ").strip():
                raise


def main(argv=None):
    args = parse_args(argv)
    payload = ada.usb.encode_cue([{"mac": args.mac, "update": ada.OFF}])
    directory = args.output_dir.expanduser()
    directory.mkdir(parents=True, exist_ok=True)
    stem = directory / time.strftime("ada-prepare-%Y%m%d-%H%M%S")
    csv_path, json_path = stem.with_suffix(".csv"), stem.with_suffix(".json")
    meta = dict(mac=args.mac, count=args.n, gap_ms=args.gap_ms, seed=args.seed,
                offline=args.offline, base=args.base, before=None, after=None, complete=False)
    samples = []
    print(f"Preparing OFF only. No GO. {args.mac}, n={args.n}, gap={args.gap_ms} ms, "
          f"offline={args.offline}, seed={args.seed}", flush=True)
    with ada.console(args.port) as fd:
        ada.handshake(fd)
        state = ada.request(fd, "status")
        if state != "OK IDLE":
            raise RuntimeError(f"{state}. Check the cue and clear with ping first.")
        pong = ada.request(fd, "ping")
        if pong != "OK PONG " + args.mac:
            raise RuntimeError(f"Unexpected discovery: {pong}")
        meta["before"] = read_stats(args.base, begin_rssi=True)
        print(csv_path, json_path, flush=True)
        with csv_path.open("x", newline="") as file, json_path.open("x") as info:
            json.dump(meta, info, indent=2)
            info.flush()
            try:
                if args.offline:
                    input("Disconnect from the maintenance AP, then press Enter: ")
                run_benchmark(fd, payload, args, file, samples)
                if args.offline:
                    input("Reconnect to the maintenance AP, then press Enter: ")
                meta["after"] = final_snapshot(args.base)
                attempts = sum(s.result.attempts for s in samples)
                delta = compare_stats(meta["before"], meta["after"], attempts)
                if delta["stored"] > len(samples):
                    raise ValueError("More stored prepares than cues")
                if delta["stored"] < sum(s.result.state == "READY" for s in samples):
                    raise ValueError("Fewer stored prepares than READY cues")
                report_receiver(delta, attempts)
                meta["complete"] = True
            finally:
                meta["rows"] = len(samples)
                info.seek(0)
                json.dump(meta, info, indent=2)
                info.truncate()
                info.flush()
                if samples:
                    report(samples)
        if ada.request(fd, "ping") != pong:
            raise RuntimeError("Unexpected final ping. Check controller status.")
        print("Consistency checks passed. Controller cue cleared.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, HTTPException, RuntimeError, EOFError, KeyboardInterrupt) as exc:
        sys.exit(f"Stopped ({exc or 'interrupted'}). Check status before continuing. No Prepare retry.")
