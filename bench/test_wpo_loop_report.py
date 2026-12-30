"""AI-authored offline regression cases by OpenAI GPT-6.2 Sol Fast."""

from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_loop_report as report


class SiteTotalsTest(unittest.TestCase):
    def setUp(self):
        self.source = "/capture/bench/fannkuch.ben"
        self.plan = [
            {"name": "core", "pc": 3, "resume": 5},
            {"name": "core", "pc": 8, "resume": 11},
        ]
        self.profile = {
            "schema": 1, "dropped": 0, "truncated": 0,
            "sites": [
                {"name": "core", "source": self.source, "pc": 3, "span_hits": 5, "span_misses": 2},
                {"name": "core", "source": self.source, "pc": 8, "span_hits": 3, "span_misses": 0},
                {"name": "boot", "source": "boot.ben", "pc": 0, "span_hits": 0, "span_misses": 0},
            ],
        }

    def test_successful_widths_and_misses(self):
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, False),
                         {"core": {"hits": 8, "misses": 2, "arithmetic": 19}})

    def test_unreached_is_distinct_from_forced_miss(self):
        for site in self.profile["sites"]:
            site["span_hits"] = 0
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, True),
                         {"core": {"hits": 0, "misses": 2, "arithmetic": 0}})
        self.profile["sites"][0]["span_misses"] = 0
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, False), {})

    def test_forced_hits_and_incomplete_profiles_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "forced-deoptimization"):
            report.site_totals(self.profile, self.plan, self.source, True)
        for field in ("dropped", "truncated"):
            with self.subTest(field=field):
                profile = {**self.profile, field: 1}
                with self.assertRaisesRegex(ValueError, "incomplete"):
                    report.site_totals(profile, self.plan, self.source, False)

    def test_duplicate_unplanned_and_wrong_source_counters_are_rejected(self):
        hit = self.profile["sites"][0]
        for row in (hit, {**hit, "pc": 77}, {**hit, "source": "boot.ben", "pc": 8}):
            with self.subTest(row=row):
                profile = {**self.profile, "sites": [*self.profile["sites"], row]}
                with self.assertRaisesRegex(ValueError, "unexpected span counter site"):
                    report.site_totals(profile, self.plan, self.source, False)


class TimingRowsTest(unittest.TestCase):
    ARMS = ("native", "wpo", "loops", "c")

    def setUp(self):
        self.values = {"native": 10.0, "wpo": 5.0, "loops": 6.0, "c": 2.0}
        orders = (
            ("native", "c", "wpo", "loops"),
            ("wpo", "native", "loops", "c"),
            ("loops", "wpo", "c", "native"),
            ("c", "loops", "native", "wpo"),
        )
        self.result = {
            "inputs": ["7", "9"], "builds": {},
            "warm": {arm: 200.0 for arm in self.ARMS},
            "blocks": [{"ms": {arm: self.values[arm] for arm in order}, "load": [2.5, 3]}
                       for order in orders],
            "median_ms": self.values.copy(), "wins": 0,
        }

    def rows(self, result):
        return [dict(zip(report.CSV_HEADER, row)) for row in
                report.timing_rows("fannkuch", result, self.ARMS, "stdout-hash")]

    def test_samples_keep_order_phase_and_elapsed_values(self):
        rows = self.rows(self.result)
        self.assertEqual(len(rows), 20)
        self.assertEqual([r["arm"] for r in rows[:4]], list(self.ARMS))
        self.assertEqual((rows[0]["phase"], rows[0]["block"], rows[0]["elapsed_ms"],
                          rows[0]["median_ms"], rows[0]["load_before_1m"]),
                         ("warmup", 0, 200.0, 10.0, ""))
        self.assertEqual((rows[5]["phase"], rows[5]["block"], rows[5]["position"],
                          rows[5]["arm"], rows[5]["elapsed_ms"], rows[5]["load_before_1m"]),
                         ("block", 1, 2, "c", 2.0, 2.5))

    def test_block_order_and_nonfinite_samples_are_rejected(self):
        reordered = deepcopy(self.result)
        reordered["blocks"][0]["ms"] = dict(reversed(list(reordered["blocks"][0]["ms"].items())))
        with self.assertRaisesRegex(ValueError, "invalid block"):
            self.rows(reordered)
        for sample in (float("inf"), float("nan"), 0, -1, True):
            with self.subTest(sample=sample):
                invalid = deepcopy(self.result)
                invalid["blocks"][0]["ms"]["native"] = sample
                with self.assertRaisesRegex(ValueError, "invalid block"):
                    self.rows(invalid)

    def test_reported_medians_and_wins_are_recomputed(self):
        for field, value in (("median_ms", {**self.values, "wpo": 7.0}), ("wins", 1)):
            with self.subTest(field=field):
                with self.assertRaisesRegex(ValueError, "timing summary differs"):
                    self.rows({**self.result, field: value})


class EvidenceInputTest(unittest.TestCase):
    def test_archive_pin_checks_bytes_before_interpretation(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "capture.zip"
            path.write_bytes(b"not the retained archive")
            with self.assertRaisesRegex(ValueError, "archive SHA-256 differs"):
                report.verify_path(path)

    def test_duplicate_timing_keys_fail_with_path(self):
        with self.assertRaisesRegex(ValueError, "results.json: duplicate JSON key"):
            report.read_json(lambda _: b'{"wpo":5,"wpo":7}', "results.json")


if __name__ == "__main__":
    unittest.main()
