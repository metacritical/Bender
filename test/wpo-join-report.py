"""AI-authored rejection tests for the live join timing report."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
from wpo_join_report import control, summarize


class JoinTimings(unittest.TestCase):
    def setUp(self):
        self.rows = ["block,order,calls,checksum,vm_ms,machine_c_ms,vm_hits,vm_misses,"
                     "machine_c_hits,machine_c_misses"]
        for i in range(12):
            first = "machine-c" if i % 2 else "vm"
            self.rows.append(f"{i},{first}-first,20000,200040000,2,{1 + i % 3},0,0,18000,2000")

    def test_summary(self):
        self.assertEqual(summarize(self.rows), dict(vm_ms=2, machine_c_ms=2, wins=4, ties=4,
                                                   hits=216000, misses=24000))

    def test_control(self):
        rows = ["block,calls,checksum,c_ms", *[f"{i},20000,200040000,{i + 1}" for i in range(12)]]
        self.assertEqual(control(rows), 6.5)
        for changed in [rows[:-1], rows[1:], rows + rows[-1:],
                        *[[rows[0], first, *rows[2:]] for first in
                          ("1,20000,200040000,1", "0,19999,200040000,1", "0,20000,200040001,1",
                           "0,20000,200040000,nan", "0,20000,200040000,0")]]:
            with self.assertRaises(ValueError):
                control(changed)

    def test_coverage(self):
        for rows in (self.rows[:-1], self.rows[1:], self.rows + self.rows[1:2]):
            with self.assertRaises(ValueError):
                summarize(rows)

    def test_changed_sample(self):
        for index, new in enumerate(["1", "machine-c-first", "19999", "200040001", "nan",
                                     "-1", "1", "1", "17999", "1999"]):
            with self.subTest(column=index), self.assertRaises(ValueError):
                row = self.rows[1].split(",")
                row[index] = new
                summarize([self.rows[0], ",".join(row), *self.rows[2:]])


if __name__ == "__main__":
    unittest.main()
