"""AI-authored regression tests for LRU profile receipts and paired samples."""

import subprocess
import unittest

from run import LANGUAGES, contrast_summary, expected_receipt, oracle, read_sample, schedule


class ProfileTest(unittest.TestCase):
    def test_summary_matches_exact_trace(self):
        for case in ((1, 0), (1, 32), (2, 128), (7, 257), (77, 1024)):
            with self.subTest(case=case):
                receipt, counts = expected_receipt(*case)
                lines = receipt.decode().splitlines()
                trace = oracle(*case).decode().splitlines()
                self.assertEqual(lines[:2], trace[-2:])
                self.assertEqual(counts["get_hits"] + counts["get_misses"], case[1])
                self.assertEqual(counts["put_hits"] + counts["put_misses"], case[1])
                if case[1]:
                    self.assertEqual(lines[-1], trace[-3].split("|")[1])
                    self.assertEqual(lines[-2], " ".join(row.split()[2] for row in trace[-4:-2]))

    def test_sample_rejects_bad_clock_receipt_and_child(self):
        want, _ = expected_receipt(7, 257)
        self.assertEqual(read_sample(subprocess.CompletedProcess([], 0, b"1 2\n" + want, b""),
                                     want, "C/replay"),
                         {"key_generation_s": 1.0, "cache_loop_s": 2.0})
        for output, status, stderr in (
            (b"NaN 2\n" + want, 0, b""),
            (b"0 2\n" + want, 0, b""),
            (b"1 0\n" + want, 0, b""),
            (b"1 2\n" + want[:-1], 0, b""),
            (b"1 2\n" + want, 1, b""),
            (b"1 2\n" + want, 0, b"warning"),
        ):
            with self.subTest(output=output[:20], status=status, stderr=stderr):
                with self.assertRaises(ValueError):
                    read_sample(subprocess.CompletedProcess([], status, output, stderr), want, "C/replay")

    def test_order_and_ratios_pair_the_same_arms(self):
        order = schedule(0)
        self.assertCountEqual(order, [f"{language}/{arm}" for language, (_, _, arms)
                                      in LANGUAGES.items() for arm in arms])
        self.assertEqual(schedule(1), order[::-1])
        rows = [{arm: {"cache_loop_s": 2.0 if arm.endswith("/dense") else 1.0}
                 for arm in order} for _ in range(2)]
        ratios = contrast_summary(rows)
        self.assertEqual(ratios["C"]["dense/replay"], 2.0)
        self.assertEqual(ratios["Bender"]["dense-reuse/dense"], 0.5)
        self.assertNotIn("records/replay", ratios["C"])


if __name__ == "__main__":
    unittest.main()
