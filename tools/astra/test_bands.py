# SPDX-License-Identifier: AGPL-3.0-or-later
"""Synthetic PAL scheduler cases. No recordings or device access required."""
from pathlib import Path
import tempfile
import unittest

from bands import FIELD, LINE, Row, analyze, read_rows


def line(field, index, *, good=True, sync=False, offset=0):
    return Row(round(field * FIELD + (index + offset) * LINE), index, good, sync)


def pulse(field):
    return line(field, 2, sync=True)


class BandsTest(unittest.TestCase):
    def test_wrap_without_sync_preserves_repeated_row(self):
        report = analyze([pulse(0), line(0, 21), line(1, 21), pulse(2)])
        self.assertEqual(report["sync"]["replaced"], 1)
        self.assertEqual(report["drop100"]["replaced"], 1)
        self.assertEqual(report["clock_expiry"]["inferred"], 1)
        self.assertEqual(report["clock_expiry"]["consumed"], 2)
        self.assertEqual(report["clock_expiry"]["expired_at_draw"], 0)

    def test_no_second_finish_after_inferred_wrap(self):
        report = analyze([pulse(0), line(0, 308), line(1, 1), pulse(1), pulse(2)])
        self.assertEqual(report["clock"]["inferred"], 1)
        self.assertEqual(report["clock"]["duplicate_sync"], 1)

    def test_large_row_drop_without_matching_time(self):
        report = analyze([pulse(0), line(0, 222), line(0, 21, offset=202), pulse(1)])
        self.assertEqual(report["drop100"]["inferred"], 1)
        self.assertEqual(report["clock"]["inferred"], 0)

    def test_slow_gap_separates_expiry_from_replacement(self):
        report = analyze([pulse(0), line(0, 308), line(15, 29), pulse(16)])
        self.assertGreater(report["clock"]["wait_ms"]["max"], 280)
        fresh = report["clock_expiry"]
        self.assertEqual(fresh["writes"], 2)
        self.assertEqual(fresh["expired_at_draw"], 1)
        self.assertEqual(fresh["replaced"], 0)
        self.assertEqual(fresh["consumed"], 1)
        self.assertLess(fresh["wait_ms"]["max"], 20)

    def test_footprint_and_band_size(self):
        # The first 12 canvas rows become ready at active input row 32.
        report = analyze([pulse(0), line(0, 30), line(0, 31, good=False),
                          line(0, 32, good=False), pulse(1)])
        self.assertEqual(report["sync"]["wait_ms"]["max"], 0.128)

    def test_inconsistent_sync_reanchors(self):
        report = analyze([pulse(0), line(1, 2, sync=True, offset=70),
                          line(2, 21, offset=70), line(3, 2, sync=True, offset=70)])
        self.assertEqual(report["clock"]["sync_conflicts"], 1)
        self.assertEqual(report["clock"]["inferred"], 1)

    def test_ignore_unplaced_bad_blank_and_outside_window(self):
        report = analyze([line(0, 21), pulse(1), line(1, 20), line(1, 21, good=False),
                          line(1, -1, offset=30), line(1, 309), pulse(2), line(2, 21)])
        self.assertEqual(report["sync"]["writes"], 0)
        self.assertIsNone(report["sync"]["wait_ms"]["max"])

    def test_invalid_trace(self):
        with self.assertRaisesRegex(ValueError, "two sync"):
            analyze([pulse(0)])
        with self.assertRaisesRegex(ValueError, "expiry"):
            analyze([pulse(0), pulse(1)], float("nan"))
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.rows"
            path.write_text("0 100 2 1 1 1 0.0\n1 50 3 1 1 0 0.0\n")
            with self.assertRaisesRegex(ValueError, "increasing"):
                read_rows(path)


if __name__ == "__main__":
    unittest.main()
