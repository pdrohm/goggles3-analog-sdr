"""Offline replay of single-command bw4 F8 captures. Python 3.10+, no dependencies.

Time is in 15.36 MHz sample periods. Delivered means a completed record on
the radio, not receipt by the host. Never splice commands or infer the root
cause of a long stall from these headers. Use --free to remove the inferred
consumer stalls while retaining all source pauses and elapsed time.

The baseline uses 13.36 MSPS, one tick per wait, 2 slots, and 2.7 ms per
64 KiB send inferred from the successful raw USB test. "early" admits parts
and drops at 15/16, "fast" adds 10% compute rate, "both" combines them.
Overwritten samples are already inside the discard count at admission.
Unsafe parts are a separate warning: a read may be too late if the oldest
sample is still needed at part completion. Do not assume safe delivery.
No command gaps or unobserved interrupt timings are synthesized.
"""
import argparse
import struct
from bisect import bisect_right
from dataclasses import dataclass
from math import ceil, floor, isfinite
from pathlib import Path

MS = 15360
RING, RECORD, PART = 131072, 65472, 8192
HEADER = struct.Struct("<16I")
MAGIC = 0xF8A55A8F
RATE = 13.36 / 15.36


@dataclass
class Trace:
    span: int
    payload: int
    discarded: int
    pauses: list
    stalls: list
    intervals: list
    tail: int
    legacy_span: int
    legacy_pauses: list


def read_trace(stream):
    """Accept a complete command or a complete prefix. Reject changed clock units."""
    span = old_span = sent = discarded = seq = 0
    pauses, stalls, old_pauses, intervals = [], [], [], []
    previous = clock = 0
    while True:
        raw = stream.read(HEADER.size)
        tail = len(raw)
        if tail < HEADER.size:
            break
        h = HEADER.unpack(raw)
        if h[0] != MAGIC or h[1] != seq or h[3] != RECORD or h[15]:
            raise ValueError(f"record {seq}: expected continuous bw4, no rearm")
        data = stream.read(RECORD)
        if len(data) < RECORD:
            tail += len(data)
            break
        skip = h[8] - discarded
        if not 0 <= skip <= h[2] or h[10] != sent + RECORD + h[8] or h[7] < h[10]:
            raise ValueError(f"record {seq}: inconsistent sample counters")
        if seq:
            dt = ((h[9] - previous) & 0xFFFFFFFF) * 8 / 325
            intervals.append(dt)
            # Condition replay on recorded long service gaps. Blackout from
            # prior completion to one nominal compute time before the next.
            # Do not label a writer-only pause as a consumer stall.
            if dt > 20 * MS and skip > RING:
                stalls.append((clock, clock + dt - RECORD / RATE))
            clock += dt
        else:
            clock = h[7] + h[2] - skip + h[12] + h[14]
        previous = h[9]
        # Word 2 includes producer pauses inside the discard. Word 8 counts
        # produced samples only. Their difference has no internal timestamp.
        if h[2] > skip:
            pauses.append((span + skip // 2, h[2] - skip))
        span += h[2]
        # Old simulator comparison ONLY. No clipped time enters the replay.
        old_span += 40000 if h[2] > 500000 else h[2]
        added = last = 0
        for k in (11, 13):
            offset, duration = h[k:k+2]
            if not duration:
                continue
            if not last <= offset <= RECORD:
                raise ValueError(f"record {seq}: invalid pause position")
            pauses.append((span + offset + added, duration))
            old_pauses.append((old_span + offset, duration))
            last = offset
            added += duration
        span += RECORD + added
        old_span += RECORD + added
        discarded = h[8]
        sent += RECORD
        seq += 1
    if not seq:
        raise ValueError("no complete records")
    return Trace(span, sent, discarded, pauses, stalls, intervals, tail, old_span, old_pauses)


class Producer:
    """Cumulative samples written up to a given point on the source clock."""
    def __init__(self, pauses):
        self.starts, self.ends, self.total = [], [], [0]
        for start, duration in pauses:
            self.starts.append(start)
            self.ends.append(start + duration)
            self.total.append(self.total[-1] + duration)

    def __call__(self, t):
        i = bisect_right(self.starts, t)
        return t - self.total[i] + (max(0, self.ends[i-1] - t) if i else 0)


def legacy(trace):
    """Reproduce sim.py's current-policy comparator, complete records only."""
    merged = []
    for start, duration in trace.legacy_pauses:
        if merged and start < sum(merged[-1]) + 3 * MS:
            merged[-1][1] += duration
        else:
            merged.append([start, duration])
    prod = Producer(merged)
    t = consumed = sent = 0
    while t < trace.legacy_span:
        lag = prod(t) - consumed
        if lag < RECORD + 8:
            t += MS
            continue
        if lag > 3 * RING / 4:
            consumed += lag - RECORD - 512
        consumed += RECORD
        sent += RECORD
        t += RECORD / RATE
    return sent / trace.legacy_span


@dataclass
class Result:
    payload: int
    discarded: int
    pending: int
    overwritten: int
    intervals: list
    early_closes: int
    usb_wait: float
    unsafe_parts: int


def simulate(trace, *, parts=False, speed=1.0, free=False, usb_ms=2.7, guard=False):
    """Two serially drained send slots. Model uninterrupted part reads.

    A part is reserved at admission. If it would be unsafe to keep the
    oldest sample until the end of that part, flag that optimistic part.
    Source time cut-off excludes unfinished records and later drain time.
    """
    prod = Producer(trace.pauses)
    stalls = [] if free else trace.stalls
    t = cursor = dropped = overwritten = fill = sent = early = gap = 0
    if not isfinite(speed) or not isfinite(usb_ms) or speed <= 0 or usb_ms < 1:
        raise ValueError("speed must be positive and usb_ms at least 1")
    tx_end = wait = unsafe = 0
    slots, headers = [], []
    watermark = 15 * RING // 16 if parts else 3 * RING // 4
    if guard:
        watermark = min(watermark, RING - ceil(PART / (RATE * speed)))
    if watermark < max(RING // 2, RECORD + 512):
        raise ValueError("rate too low for safe admission")
    while t < trace.span:
        while gap < len(stalls) and stalls[gap][0] <= t:
            # A gap may start mid-compute. Apply it at the next admission.
            t = max(t, stalls[gap][1])
            gap += 1
        if len(slots) == 2:
            delay = max(0, ceil((slots.pop(0) - t) / MS)) * MS
            t += delay
            wait += delay
            if delay:
                continue
        if t >= trace.span:
            break
        lag = floor(prod(t)) - cursor
        need = min(PART, RECORD - fill) if parts else RECORD
        if lag < need + 8:
            t += MS
            continue
        if lag > watermark:
            overwritten += max(0, lag - RING)
            discard = (lag - (RING // 2 if parts else RECORD + 512)) // 8 * 8
            cursor += discard
            dropped += discard
            if fill:
                early += 1
        else:
            discard = 0
        if not (discard and fill):
            # Bulk admission still reads in <=8192-sample blocks.
            left = need
            while left:
                step = min(PART, left, RING - cursor % RING)
                t += step / (RATE * speed)
                if t > trace.span:
                    break
                if prod(t) - cursor > RING:
                    unsafe += 1
                cursor += step
                fill += step
                left -= step
            if t > trace.span:
                break
            if fill < RECORD:
                continue
        headers.append(t)
        sent += fill
        # Effective full-buffer service time, 1 ms fixed cost assumed.
        tx_end = max(tx_end, t) + MS * (1 + (usb_ms - 1) * (fill + 64) / 65536)
        slots.append(tx_end)
        fill = 0
    pending = trace.payload + trace.discarded - sent - dropped
    if pending < 0 or pending < fill:
        raise ArithmeticError("replay consumed unavailable samples")
    return Result(sent, dropped, pending, overwritten,
                  [b - a for a, b in zip(headers, headers[1:])], early, wait, unsafe)


def timing(intervals):
    if not intervals:
        return "n/a"
    ordered = sorted(intervals)
    return f"{ordered[ceil(.95 * len(ordered))-1]/MS:.2f}/{ordered[-1]/MS:.2f}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", type=Path, nargs="+")
    parser.add_argument("--free", action="store_true", help="omit inferred service stalls")
    parser.add_argument("--guard", action="store_true",
                        help="reserve a full part of worst-case input during early reads")
    parser.add_argument("--usb-ms", type=float, default=2.7, help="full-buffer send time")
    args = parser.parse_args()
    if not 1 <= args.usb_ms < float("inf"):
        parser.error("--usb-ms must be finite and at least 1")
    print("Delivery % of full timeline except legacy (shortened), intervals p95/max ms.")
    print("Consumer stalls:", "removed" if args.free else "conditioned on observed long intervals")
    print("Early reserve:", "whole part" if args.guard else "15/16 watermark",
          "USB ms:", args.usb_ms)
    print("file measured legacy baseline early fast both observed_ms baseline_ms stalls "
          "baseline_overwritten_samples pending_samples omitted_tail_bytes unsafe_parts(baseline/early/fast/both)")
    for path in args.files:
        try:
            with path.open("rb") as stream:
                tr = read_trace(stream)
            models = [simulate(tr, parts=p, speed=s, free=args.free, usb_ms=args.usb_ms,
                               guard=args.guard)
                      for s in (1.0, 1.1) for p in (False, True)]
        except (ValueError, OSError) as exc:
            parser.error(f"{path.name}: {exc}")
        baseline = models[0]
        print(path.name, f"{100*tr.payload/tr.span:.2f}", f"{100*legacy(tr):.2f}",
              *(f"{100*x.payload/tr.span:.2f}" for x in models),
              timing(tr.intervals), timing(baseline.intervals), len(tr.stalls),
              baseline.overwritten, baseline.pending, tr.tail,
              '/'.join(str(x.unsafe_parts) for x in models))


if __name__ == "__main__":
    main()
