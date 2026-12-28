"""AI-authored sieve diagnostic receipt and integration tests."""

import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

import run


class TestReceipts(unittest.TestCase):
    def setUp(self):
        self.primes = [2, 3, 5]
        self.expected = run.reference(self.primes)

    def test_known_work(self):
        self.assertEqual(self.expected, {
            "primes": 3, "last_prime": 5, "prime_checksum": 132874,
            "candidates": 4, "modulo_tests": 4, "stages": 4, "trial_checksum": 3100253,
        })

    def test_bad_canonical_prefix_is_rejected(self):
        with self.assertRaisesRegex(run.ProfileError, "candidate 3"):
            run.reference([2, 5])

    def test_rejects_audit_work_or_sequence_mismatch(self):
        got = self.expected
        correct = f"3 5 {got['prime_checksum']} 0 4 4 7 7 4 {got['trial_checksum']}\n2\n3\n5\n"
        work, elapsed = run.validate_output(correct, "fiber", self.primes, got, audit=True)
        self.assertEqual((work["fiber_transfers"], elapsed), (14, 0))
        wrong = [
            correct.replace("7 7", "7 6"),             # missing delivery
            correct.replace(str(got["trial_checksum"]), "0"),
            correct.replace("\n2\n3\n", "\n3\n2\n"),   # same prime set, wrong order
        ]
        for receipt in wrong:
            with self.subTest(receipt=receipt), self.assertRaises(run.ProfileError):
                run.validate_output(receipt, "fiber", self.primes, got, audit=True)

    def test_timing_receipt_must_be_uninstrumented(self):
        summary = f"3 5 {self.expected['prime_checksum']} 0.01"
        output = summary + " 0 0 0 0 0 0\n"
        _, elapsed = run.validate_output(output, "fiber", [], self.expected, audit=False)
        self.assertEqual(elapsed, 0.01)
        for receipt in (output + "2\n", summary + " 4 4 7 7 4 99\n",
                        output.replace("0.01", "nan"), output.replace("3 5", "3 7")):
            with self.subTest(receipt=receipt), self.assertRaises(run.ProfileError):
                run.validate_output(receipt, "fiber", [], self.expected, audit=False)


class TestBenderAudit(unittest.TestCase):
    def test_all_arms_and_edge_sizes(self):
        bender = Path(os.environ.get("SIEVE_TEST_BENDER", run.ROOT / "build/bender")).resolve()
        result = subprocess.run(
            [sys.executable, "-B", str(run.HERE / "run.py"), "--bender", str(bender),
             "--sizes", "0", "1", "10", "100"],
            cwd=run.ROOT, stdin=subprocess.DEVNULL, capture_output=True, text=True,
            timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["blocks"], 0)
        expected_work = [(0, 0, 0), (1, 0, 1), (28, 69, 79), (540, 5745, 5845)]
        for case, (candidates, tests, pulls) in zip(report["cases"], expected_work, strict=True):
            self.assertNotIn("samples", case)
            self.assertEqual(set(case["work"]), set(run.ARMS))
            for arm, work in case["work"].items():
                with self.subTest(size=case["n"], arm=arm):
                    self.assertEqual(work["candidates"], candidates)
                    self.assertEqual(work["modulo_tests"], tests)
                    self.assertEqual(work["pulls"], 0 if arm == "flat" else pulls)
                    self.assertEqual(work["deliveries"], work["pulls"])
                    self.assertEqual(work["stages"], case["n"] + 1)
                    self.assertEqual(work["fiber_transfers"], 2 * pulls if arm in run.FIBER_ARMS else 0)


if __name__ == "__main__":
    unittest.main()
