"""AI-authored harness unit tests; no compiler or timing workload is run."""

from collections import Counter
from pathlib import Path
import tempfile
import unittest

from panel import NAMES, checked_rows, schedule, summarize
from panel_build import arm_plan, selective_native
from matrix_calls import transform as matrix_calls_transform


class PanelTest(unittest.TestCase):
    def test_partial_arms_are_smoke_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            paths = {name: Path(tmp) / f"{name}.py" for name in ("fill", "small")}
            paths["small"].touch()
            with self.assertRaisesRegex(ValueError, "partial arms require --smoke"):
                arm_plan(paths, smoke=False)
            present, absent = arm_plan(paths, smoke=True)
            self.assertEqual(tuple(present), ("baseline", "typed_only"))
            self.assertEqual(absent, ["bulk_only", "combined"])
            paths["fill"].touch()
            present, absent = arm_plan(paths, smoke=False)
            self.assertEqual(present["combined"], ("fill", "small"))
            self.assertFalse(absent)

    def test_static_selection_refuses_both_paths_only_for_fill(self):
        manifest = "12 buffer-rand!\n4 unrelated\n7 randmatmul\n"
        c = "\n".join(
            f"case {i}: ok = bender_native_register(f, &nx_{i}_code); break;\n"
            f"    bender_native_registry_add(&nx_{i}_code);" for i in (12, 4, 7)
        )
        actual, names, refused = selective_native(c, manifest, True)
        self.assertEqual(refused, {"12": "buffer-rand!", "7": "randmatmul"})
        self.assertEqual(names["4"], "unrelated")
        self.assertIn("case 4: ok = bender_native_register(f, &nx_4_code); break;", actual)
        self.assertIn("bender_native_registry_add(&nx_4_code);", actual)
        for i in (12, 7):
            self.assertIn(f"case {i}: break;", actual)
            self.assertNotIn(f"bender_native_registry_add(&nx_{i}_code);", actual)
        missing_registry = c.replace("    bender_native_registry_add(&nx_12_code);", "")
        with self.assertRaisesRegex(ValueError, "exactly one occurrence"):
            selective_native(missing_registry, manifest, True)
        with self.assertRaisesRegex(ValueError, "both expected"):
            selective_native(c, "4 unrelated\n", True)

    def test_matrix_calls_adds_only_the_metered_arm(self):
        with tempfile.TemporaryDirectory() as tmp:
            paths = {name: Path(tmp) / f"{name}.py" for name in ("fill", "small", "amortize")}
            for path in paths.values():
                path.touch()
            with self.assertRaisesRegex(ValueError, "requires the bulk normal control"):
                arm_plan(paths, smoke=False)
            paths["normal"] = Path(tmp) / "normal.py"
            paths["normal"].touch()
            enabled, skipped = arm_plan(paths, smoke=False)
            self.assertEqual(enabled["combined_normal"], ("fill", "small", "normal"))
            self.assertEqual(enabled["combined_amortized"], ("fill", "small", "normal", "amortize"))
            self.assertFalse(skipped)
        self.assertEqual(matrix_calls_transform('(os/getenv "BENDER_SMALL_MATRIX_MODULE")'),
                         '(os/getenv "BENDER_AMORTIZED_MATRIX_MODULE")')

    def test_suite_parser_rejects_absent_duplicate_or_nonpositive_rows(self):
        stdout = "".join(f"bender,{name},1.23\n" for name in NAMES)
        self.assertEqual(list(checked_rows("test", stdout, "bender")), list(NAMES))
        for malformed in (stdout.splitlines()[0], stdout + stdout.splitlines()[0],
                          stdout.replace("1.23", "0"), stdout.replace("1.23", "nan"),
                          stdout + "julia,recursion_fibonacci,1.23\n"):
            with self.subTest(malformed=malformed), self.assertRaises(ValueError):
                checked_rows("test", malformed, "bender")
        checks = "".join(f"check,{name},-0\n" for name in NAMES)
        self.assertEqual(set(checked_rows("test", stdout + checks, "check", True).values()), {"-0"})

    def test_schedule_is_position_balanced_and_reverse_cycle_balances_pairs(self):
        arms = ["baseline", "bulk_only", "typed_only", "combined", "julia"]
        blocks = list(schedule(arms, 2))
        self.assertEqual(len(blocks), 10)
        for cycle in (blocks[:5], blocks[5:]):
            for position in zip(*cycle, strict=True):
                self.assertEqual(Counter(position), Counter(arms))
            for block in cycle:
                self.assertEqual(Counter(block), Counter(arms))
        preceding = Counter(pair for order in blocks for pair in zip(order, order[1:]))
        self.assertEqual(len(preceding), 20)
        self.assertEqual(set(preceding.values()), {2})
        arms.insert(-1, "combined_normal")
        blocks = list(schedule(arms, 1))
        self.assertEqual(len(blocks), 6)
        for position in zip(*blocks, strict=True):
            self.assertEqual(Counter(position), Counter(arms))
        preceding = Counter(pair for order in blocks for pair in zip(order, order[1:]))
        self.assertEqual(len(preceding), 30)
        self.assertEqual(set(preceding.values()), {1})
        arms.insert(-1, "combined_amortized")
        arms.insert(-1, "combined_normal_mandel")
        blocks = list(schedule(arms, 2))
        self.assertEqual(len(blocks), 16)
        for cycle in (blocks[:8], blocks[8:]):
            for position in zip(*cycle, strict=True):
                self.assertEqual(Counter(position), Counter(arms))
        preceding = Counter(pair for order in blocks for pair in zip(order, order[1:]))
        self.assertEqual(len(preceding), 56)
        self.assertEqual(set(preceding.values()), {2})

    def test_summary_preserves_pairing_not_difference_of_medians(self):
        def samples(ms):
            return dict(process_ms=ms, kernel_min_of_five_ms=dict.fromkeys(NAMES, ms / 10))
        blocks = [
            dict(index=1, samples={"baseline": samples(10), "bulk": samples(5)}),
            dict(index=2, samples={"baseline": samples(20), "bulk": samples(4)}),
        ]
        proc = summarize(blocks, ["baseline", "bulk"])["process_ms"]
        self.assertEqual(proc["median_ms"], {"baseline": 15, "bulk": 4.5})
        self.assertEqual(proc["paired"]["bulk/baseline"], [
            {"block": 1, "delta_ms": -5, "ratio": .5},
            {"block": 2, "delta_ms": -16, "ratio": .2},
        ])


if __name__ == "__main__":
    unittest.main()
