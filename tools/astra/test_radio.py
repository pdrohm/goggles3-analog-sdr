"""Synthetic bw4 records only. Run with python3 -B -m unittest test_radio."""
import io
import unittest

from radio import HEADER, MAGIC, MS, RECORD, RING, Producer, legacy, read_trace, simulate


def record(seq, *, skip=0, total=0, hidden=0, pauses=(), clock=0, rearm=0):
    consumed = (seq + 1) * RECORD + total
    marks = [0xFFFFFFFF, 0, 0xFFFFFFFF, 0]
    for i, pair in enumerate(pauses):
        marks[2*i:2*i+2] = pair
    return HEADER.pack(MAGIC, seq, skip + hidden, RECORD, 0, 0, 0, consumed, total,
                       clock, consumed, *marks, rearm) + bytes(RECORD)


class RadioTests(unittest.TestCase):
    def test_clock_wrap_and_hidden_pause(self):
        first = record(0, clock=0xFFFFFFFF - 623999)
        second = record(1, skip=100, total=100, hidden=13, clock=624000,
                        pauses=((1, 5), (10, 7)))
        tr = read_trace(io.BytesIO(first + second))
        self.assertEqual(tr.intervals, [2 * MS])
        self.assertEqual(tr.span, 2 * RECORD + 125)
        self.assertEqual(tr.discarded, 100)
        self.assertEqual(tr.pauses, [(RECORD + 50, 13), (RECORD + 114, 5),
                                     (RECORD + 128, 7)])
        prod = Producer(tr.pauses)
        self.assertEqual(prod(tr.span), tr.payload + tr.discarded)
        self.assertEqual(prod(RECORD + 60), RECORD + 50)

    def test_truncation(self):
        for tail in [1, 63, 64, 16384, 65535]:
            tr = read_trace(io.BytesIO(record(0) + record(1)[:tail]))
            self.assertEqual(tr.payload, RECORD)
            self.assertEqual(tr.tail, tail)
        with self.assertRaises(ValueError):
            read_trace(io.BytesIO(record(0)[:-1]))

    def test_bad_counters(self):
        for bad in (record(2), record(1, total=10), record(1, rearm=1),
                    record(1, pauses=((RECORD + 1, 20),)), bytes(64)):
            with self.assertRaises(ValueError):
                read_trace(io.BytesIO(record(0) + bad))

    def test_long_gap_is_preserved(self):
        lost = 100 * MS
        stream = b"".join(record(i, clock=i * 624000 * 5) for i in range(10))
        stream += record(10, skip=lost, total=lost, clock=150 * 624000)
        for i in range(11, 45):
            stream += record(i, total=lost, clock=(100 + 5 * i) * 624000)
        tr = read_trace(io.BytesIO(stream))
        self.assertEqual(tr.span, 45 * RECORD + lost)
        self.assertEqual(tr.legacy_span, 45 * RECORD + 40000)
        self.assertEqual(len(tr.stalls), 1)
        self.assertEqual(tr.stalls[0][0], RECORD + 45 * MS)
        observed = simulate(tr)
        self.assertGreater(observed.overwritten, RING)
        self.assertGreater(max(observed.intervals), 95 * MS)
        self.assertLess(observed.payload, simulate(tr, free=True).payload)
        self.assertLess(observed.payload / tr.span, legacy(tr))
        for parts in (False, True):
            for speed in (1.0, 1.1):
                result = simulate(tr, parts=parts, speed=speed, guard=True)
                self.assertEqual(result.unsafe_parts, 0)
                self.assertEqual(result.payload + result.discarded + result.pending,
                                 tr.payload + tr.discarded)
                self.assertLessEqual(result.overwritten, result.discarded)

    def test_invalid_rates(self):
        tr = read_trace(io.BytesIO(record(0)))
        for speed in (0, 0.1, float("inf"), float("nan")):
            with self.assertRaises(ValueError):
                simulate(tr, speed=speed, guard=True)
        with self.assertRaises(ValueError):
            simulate(tr, usb_ms=float("nan"))

    def test_sender_backpressure(self):
        tr = read_trace(io.BytesIO(b"".join(record(i) for i in range(100))))
        slow = simulate(tr, usb_ms=12)
        self.assertGreater(slow.usb_wait, 0)
        self.assertLess(slow.payload, simulate(tr).payload)
        self.assertEqual(simulate(tr, parts=True, guard=True).unsafe_parts, 0)


if __name__ == "__main__":
    unittest.main()
