"""Check completeness, provenance and historical arithmetic.

CSV tests AI-authored by OpenAI GPT-6.2 Sol Fast; paired history checks by OpenAI GPT-6.2 Astra.
"""

import csv
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_game_history as ledger


class GameHistory(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "capture.csv"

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
        self.assertIn("| fasta | 700000 | 786.730 | 132.301 | 798.900 |", data_rows[0])
        self.assertIn("Earlier WPO 2.227×; WPO 2.500×; Experiment 2.289×", report)
        self.assertIn("49/54", report)

    def test_same_format_new_revision(self):
        def change_revision(rows):
            for row in rows:
                row["revision"] = "a" * 40
            rows.reverse()

        capture = self.edited_csv(ledger.CAPTURE, change_revision)
        revision, medians, _ = ledger.read_capture(capture)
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
                             ("stdout_sha256", "f" * 64), ("c_ns", "unscored"),
                             ("load_flagged", "2"), ("block", "1"), ("wpo_ns", "0")):
            with self.subTest(field=field):
                path = self.edited_csv(ledger.REFERENCE, lambda rows: rows[3].update({field: value}))
                with self.assertRaises(ValueError):
                    ledger.read_reference(path)

    def test_missing_historical_block(self):
        path = self.edited_csv(ledger.REFERENCE, lambda rows: rows.pop())
        with self.assertRaisesRegex(ValueError, "missing block"):
            ledger.read_reference(path)


if __name__ == "__main__":
    unittest.main()
