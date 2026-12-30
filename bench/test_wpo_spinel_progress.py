"""Check completeness, provenance and historical gap arithmetic.

Run with python3 -B bench/test_wpo_spinel_progress.py.
AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import csv
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_spinel_progress as ledger


class SpinelProgress(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "capture.csv"
        self.reference = ledger.read_reference(ledger.REFERENCE)

    def edited_csv(self, source, edit):
        with source.open(encoding="utf-8", newline="") as stream:
            reader = csv.DictReader(stream)
            rows = list(reader)
            fields = reader.fieldnames
        edit(rows)
        with self.path.open("w", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=fields)
            writer.writeheader()
            writer.writerows(rows)
        return self.path

    def test_tracked_inputs_reproduce_all_nine(self):
        report = ledger.report(ledger.CAPTURE)
        data_rows = [line for line in report.splitlines() if line.startswith("| ")][1:]
        self.assertEqual([line.split("|")[1].strip() for line in data_rows], list(ledger.CASES))
        self.assertIn("| fasta | 700000 | 786.730 | 191.703 | 6/6 | 798.900 |", data_rows[0])
        self.assertIn("Old WPO 2.062×; WPO 2.119×; Uniform candidate 1.940×", report)
        self.assertIn("49/54", report)
        self.assertIn("historical comparison only", report)

    def test_same_format_new_revision(self):
        def change_revision(rows):
            for row in rows:
                row["revision"] = "a" * 40
            rows.reverse()

        capture = self.edited_csv(ledger.CAPTURE, change_revision)
        revision, medians, _ = ledger.read_capture(capture, self.reference)
        self.assertEqual(revision, "a" * 40)
        self.assertAlmostEqual(medians["nbody", "experimental"], 737.7722505)

    def test_capture_mismatched_or_unscored_cell_blocks_report(self):
        for field, value, message in (
            ("input", "123", "input mismatch"),
            ("stdout_sha256", "f" * 64, "output digest mismatch"),
            ("binary_sha256", "f" * 64, "mixed binaries"),
            ("revision", "a" * 40, "exactly one revision"),
            ("arm", "experimental", "unexpected block, position or arm"),
            ("median_ms", "0.001", "median does not match"),
            ("elapsed_ms", "nan", "invalid number"),
            ("median_ms", "", "missing or invalid number"),
            ("load_after_1m", "9", "inconsistent block load"),
        ):
            with self.subTest(field=field, value=value):
                path = self.edited_csv(ledger.CAPTURE, lambda rows: rows[0].update({field: value}))
                with self.assertRaisesRegex(ValueError, message):
                    ledger.report(path)

    def test_missing_workload_or_launch_blocks_report(self):
        def drop_workload(rows):
            rows[:] = [row for row in rows if row["workload"] != "fannkuch"]

        for edit in (lambda rows: rows.pop(), drop_workload):
            path = self.edited_csv(ledger.CAPTURE, edit)
            with self.assertRaisesRegex(ValueError, "incomplete nine-workload timing blocks"):
                ledger.report(path)

    def test_mismatched_or_unscored_historical_cell(self):
        for field, value in (("input", "FASTA 1000"), ("stdin_sha256", "c" * 64),
                             ("stdout_sha256", "f" * 64), ("spinel_ms", "unscored"),
                             ("historical_wpo_ms", "0")):
            with self.subTest(field=field):
                path = self.edited_csv(ledger.REFERENCE, lambda rows: rows[3].update({field: value}))
                with self.assertRaises(ValueError):
                    ledger.read_reference(path)

    def test_archive_pin_is_required(self):
        self.path.write_bytes(b"unverified archive")
        with self.assertRaisesRegex(ValueError, "historical ZIP SHA-256 mismatch"):
            ledger.extract_reference(self.path)

    def test_gap_ratio_and_required_reduction(self):
        self.assertEqual(ledger.gap_metrics(200, 50), (150, 4, 75))
        self.assertEqual(ledger.gap_metrics(50, 50), (0, 1, 0))
        self.assertEqual(ledger.gap_metrics(25, 50), (-25, 0.5, 0))


if __name__ == "__main__":
    unittest.main()
