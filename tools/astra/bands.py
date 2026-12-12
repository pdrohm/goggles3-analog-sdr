#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Replay PAL FPV_ROWS traces against the audit's ideal band scheduler.

Run bands.py A.rows B.rows. Each input is a single fpv_host decoder epoch.
Use the host settings in docs/astra/INDEPENDENT_AUDIT.md and FPV_ROWS.
Only good active writes between first and last sync are scored. Unplaced
backfills, worker contention, previously displayed content and panel scanout
are outside the model. Wait measures input sample time until first blit use.
"""
import argparse
from bisect import bisect_right
from dataclasses import dataclass
import json
import math
from pathlib import Path

SAMPLES_MS = 15360
FIELD = 20 * SAMPLES_MS
LINE = FIELD / 312.5
HEIGHT = 360
# fpv.c blit_row_a: each output row interpolates A[y] and A[y]+1.
A = tuple(21 + min(286, max(0, math.floor((y + 0.5) * 288 / HEIGHT - 0.5)))
          for y in range(HEIGHT))


@dataclass(frozen=True)
class Row:
    end: int
    index: int
    good: bool
    sync: bool


def read_rows(path):
    rows = []
    with path.open() as source:
        for number, line in enumerate(source, 1):
            try:
                _, end, index, _, good, sync = map(int, line.split()[:6])
                if end < 0 or (rows and end <= rows[-1].end):
                    raise ValueError("expected one increasing input clock")
                if good not in (0, 1) or sync not in (0, 1) or (sync and index < 0):
                    raise ValueError("invalid flags or unplaced sync")
            except ValueError as error:
                raise ValueError(f"{path}:{number}: {error}") from error
            rows.append(Row(end, index, bool(good), bool(sync)))
    return rows


def ms_stats(ticks):
    """Linearly interpolated percentiles in ms. Missing measurements stay null."""
    values = sorted(ticks)

    def percentile(p):
        if not values:
            return None
        pos = (len(values) - 1) * p / 100
        lo, hi = math.floor(pos), math.ceil(pos)
        value = values[lo] + (values[hi] - values[lo]) * (pos - lo)
        return round(value / SAMPLES_MS, 4)

    return {key: percentile(p) for key, p in
            (("p50", 50), ("p95", 95), ("p99", 99), ("max", 100))}


def simulate(rows, policy, expiry_ms=None):
    """Start locked at rows[0]. Count each new active write exactly once."""
    pending = {}
    waits = []
    replaced = expired = inferred = conflicts = duplicates = writes = 0
    cursor = 0
    previous = rows[0].index
    origin = rows[0].end - previous * LINE
    generation = 0

    def draw(stop, now):
        nonlocal cursor, expired
        if stop <= cursor:
            return
        # A is monotonic and increases by at most one, so the union is contiguous.
        for index in range(A[cursor], A[stop - 1] + 2):
            stamp = pending.pop(index, None)
            if stamp is not None:
                age = now - stamp
                if expiry_ms is not None and age > expiry_ms * SAMPLES_MS:
                    expired += 1
                else:
                    waits.append(age)
        cursor = stop

    for row in rows[1:]:
        if row.index < 0:
            continue
        boundary = row.sync
        if policy == "drop100":
            boundary |= previous - row.index > 100
        elif policy == "clock":
            # Mirror the PAL sync tolerance. Real sync re-anchors after a
            # phase discontinuity. A wrap and late sync must finish only once.
            start = row.end - row.index * LINE
            field = round((start - origin) / FIELD)
            consistent = abs(start - origin - field * FIELD) <= 3 * LINE
            if consistent and field >= generation:
                boundary = field > generation
                if row.sync and not boundary:
                    duplicates += 1
                generation = field
            elif row.sync:
                conflicts += 1
                origin, generation = start, 0
        elif policy != "sync":
            raise ValueError(f"unknown policy: {policy}")

        if boundary:
            draw(HEIGHT, row.end)
            cursor = 0
            inferred += not row.sync
        previous = row.index
        if row.good and 21 <= row.index <= 308:
            writes += 1
            replaced += row.index in pending
            pending[row.index] = row.end
        if not row.sync:
            ready = bisect_right(A, row.index - 3)
            if ready - cursor >= 12:
                draw(ready, row.end)

    assert writes == replaced + expired + len(waits) + len(pending)
    return dict(writes=writes, consumed=len(waits), replaced=replaced,
                expired_at_draw=expired, pending=len(pending), wait_ms=ms_stats(waits),
                inferred=inferred, sync_conflicts=conflicts, duplicate_sync=duplicates)


def analyze(rows, expiry_ms=20):
    if not math.isfinite(expiry_ms) or expiry_ms <= 0:
        raise ValueError("expiry must be positive and finite")
    syncs = [i for i, row in enumerate(rows) if row.sync]
    if len(syncs) < 2:
        raise ValueError("at least two sync events required")
    window = rows[syncs[0]:syncs[-1] + 1]
    times = [rows[i].end for i in syncs]
    return dict(syncs=len(syncs), span_ms=(times[-1] - times[0]) / SAMPLES_MS,
                sync_interval_ms=ms_stats(b - a for a, b in zip(times, times[1:])),
                expiry_ms=expiry_ms, sync=simulate(window, "sync"),
                drop100=simulate(window, "drop100"),
                clock=simulate(window, "clock"),
                clock_expiry=simulate(window, "clock", expiry_ms))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", nargs="+", type=Path)
    parser.add_argument("--expiry-ms", type=float, default=20)
    args = parser.parse_args()
    for path in args.traces:
        try:
            result = analyze(read_rows(path), args.expiry_ms)
        except (OSError, ValueError) as error:
            parser.error(f"{path}: {error}")
        print(json.dumps({"trace": path.name, **result}))


if __name__ == "__main__":
    main()
