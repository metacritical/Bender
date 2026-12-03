"""AI-authored admission tests: refuse loops whose effects the lowering cannot replay."""

import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from compile import regions


class ScanPlan(unittest.TestCase):
    loop = ("call1 11 1 7", "lt 5 11 2", "jmpno 5 3", "addim 7 7 1", "jmp -4", "ret 7")

    def plan(self, ins):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "sites"
            # Words are copied into the binding guard; these tests exercise
            # selection on encoded compiler operands, not native execution.
            p.write_text("D\t4\t7363616e\n" + "".join(f"I\t{k}\t{k}\t{s}\n" for k, s in enumerate(ins)))
            return regions(p)

    def test_index_pivot_or_value_alias(self):
        for k, change in [
            (0, "call1 11 7 7"),
            (1, "lt 7 11 2"),
            (1, "lt 5 11 7"),
            (1, "lt 5 11 11"),
            (1, "lt 5 10 2"),
        ]:
            ops = list(self.loop)
            ops[k] = change
            with self.subTest(change=change):
                self.assertEqual([], self.plan(ops))

    def test_control_or_side_effect_changed(self):
        for k, change in [
            (2, "jmpno 4 3"),
            (2, "jmpno 5 2"),
            (3, "put 1 7 11"),
            (3, "addim 7 6 1"),
            (4, "jmp -3"),
        ]:
            ops = list(self.loop)
            ops[k] = change
            with self.subTest(change=change):
                self.assertEqual([], self.plan(ops))
        self.assertEqual([], self.plan(self.loop[:-1]))

    def test_local_rule_relocates_and_reverses(self):
        ops = ["ldi 0 7", *self.loop]
        ops[2] = "gte 5 11 2"
        ops[4] = "subim 7 7 1"
        (site,) = self.plan(ops)
        self.assertEqual(
            (1, ">=", -1, 1, 7), tuple(site[k] for k in ("head", "cmp", "delta", "array", "idx"))
        )


if __name__ == "__main__":
    unittest.main()
