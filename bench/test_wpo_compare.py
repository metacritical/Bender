"""AI-authored checks for phase-over-phase timing review."""
import io
import unittest
from wpo_compare import compare


class Compare(unittest.TestCase):
    def test_parallel_speedup_still_needs_review(self):
        key = ('game', 'fasta', 'bender-aot-native')
        row = dict(status='accepted', jobs='4', samples_ms='2;2;2;2;2')
        stream = io.StringIO()
        self.assertEqual(compare({key: row}, {key: dict(row, samples_ms='1;1;1;1;1')}, stream), (1, 1))
        self.assertIn('matched,True', stream.getvalue())

    def test_regressions_and_gaps(self):
        old = dict(status="accepted", samples_ms="9;10;10;11;80")
        keys = [("game", str(i), "bender-aot-native") for i in range(5)]
        before = dict.fromkeys(keys, old)
        after = {keys[0]: dict(old, samples_ms="10;11;11;11;12"),
                 keys[1]: dict(status="timeout"), keys[2]: old,
                 keys[3]: dict(old, load_flagged_blocks="1")}
        out = io.StringIO()
        self.assertEqual(compare(before, after, out), (3, 4))
        self.assertIn("+10.00000,False,slower", out.getvalue())
        self.assertEqual(out.getvalue().count("lost"), 2)

    def test_incomplete(self):
        bad = {("game", "fasta", "bender"): dict(status="accepted", samples_ms="1")}
        with self.assertRaises(ValueError):
            compare(bad, bad, io.StringIO())


if __name__ == "__main__":
    unittest.main()
