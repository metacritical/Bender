"""AI-authored regressions for the Game array-layout comparison runner."""

from collections import Counter
from itertools import permutations
from subprocess import CompletedProcess
import unittest

from wpo_spec_layout import (
    ALLOCATIONS, ARMS, GAME, HINT_KIND, SIGNATURES, SIZES,
    block_orders, checked_output, spec_source, typed_source,
)


class LayoutComparison(unittest.TestCase):
    def test_spec_sources_retain_inferred_implementation(self):
        for name in SIZES:
            source = (GAME / f"{name}.ben").read_text(encoding="utf-8")
            generated = spec_source(name, source)
            import_line = "(import bender.clj.spec :as s)\n"
            self.assertTrue(generated.startswith(import_line))
            start = generated.index("(s/fdef ")
            end = generated.index("(defn main [&]")
            self.assertEqual(generated[len(import_line):start] + generated[end:],
                             typed_source(name, source, hinted=False))
            self.assertEqual(generated.count("(s/fdef "), len(SIGNATURES[name]))
            for signature, metadata, _ in SIGNATURES[name]:
                line = next(s for s in generated.splitlines() if s.startswith(f"(s/fdef {signature.split()[1]} "))
                self.assertEqual(line.count("(s/tvec "), metadata.count(":array"))

    def test_variants_change_only_allocations_and_hint_metadata(self):
        for name in SIZES:
            canonical = (GAME / f"{name}.ben").read_bytes().decode("utf-8")
            for hinted in (True, False):
                with self.subTest(name=name, hinted=hinted):
                    generated = typed_source(name, canonical, hinted=hinted)
                    self.assertEqual(generated, typed_source(name, canonical, hinted=hinted))
                    self.assertNotIn("array/new-filled", generated)
                    self.assertEqual(generated.count(":hint"), len(SIGNATURES[name]) if hinted else 0)
                    for old, new in ALLOCATIONS[name]:
                        self.assertEqual(generated.count(new), 1)
                        generated = generated.replace(new, old)
                    for start, metadata, parameters in SIGNATURES[name]:
                        updated = metadata.replace(":array", HINT_KIND[name]) if hinted else ""
                        signature = start + updated + parameters
                        self.assertEqual(generated.count(signature), 1)
                        generated = generated.replace(signature, start + metadata + parameters)
                    self.assertEqual(generated, canonical)

    def test_source_drift_is_rejected(self):
        for name in SIZES:
            canonical = (GAME / f"{name}.ben").read_bytes().decode("utf-8")
            old, new = ALLOCATIONS[name][0]
            for source, error in (
                (canonical.replace(old, new), "array/new-filled count"),
                (canonical + f"\n{old}\n", "array/new-filled count"),
                (canonical.replace(old, old + " # changed"), "source anchor"),
                (canonical + "\n(defn extra {:hint {:returns :long}} [] 1)\n", ":hint count"),
                (canonical.replace(":array", ":tuple", 1), "source anchor"),
            ):
                for hinted in (True, False):
                    with self.subTest(name=name, error=error, hinted=hinted):
                        with self.assertRaisesRegex(ValueError, error):
                            typed_source(name, source, hinted=hinted)

    def test_balanced_alternating_blocks(self):
        blocks = list(block_orders())
        self.assertEqual(len(blocks), 2 * len(ARMS))
        for (workloads, arms), (next_workloads, next_arms) in zip(blocks[::2], blocks[1::2]):
            self.assertEqual(workloads, tuple(SIZES))
            self.assertEqual(next_workloads, workloads[::-1])
            self.assertEqual(next_arms, arms[::-1])
            self.assertCountEqual(arms, ARMS)
        orders = [arms for _, arms in blocks]
        for position in zip(*orders):
            self.assertEqual(Counter(position), dict.fromkeys(ARMS, 2))
        adjacent = Counter(pair for arms in orders for pair in zip(arms, arms[1:]))
        self.assertEqual(adjacent, dict.fromkeys(permutations(ARMS, 2), 2))

    def test_output_gate_is_byte_exact_and_rejects_refused_registration(self):
        expected = b"a\nb\n"
        registration = b"native_init: registered 3 wrappers\n"
        success = CompletedProcess(["image", "7"], 0, expected, registration)
        self.assertEqual(checked_output(success, expected, native=True)["reported_wrappers"], 3)
        for status, stdout, stderr, native in (
            (0, expected, registration, False),
            (0, expected, registration + b"native executor registration refused id=3\n", True),
            (0, expected.rstrip(), b"", True),
            (1, expected, b"", True),
        ):
            with self.subTest(status=status, stdout=stdout, stderr=stderr, native=native):
                with self.assertRaisesRegex(RuntimeError, "expected"):
                    checked_output(CompletedProcess(["image", "7"], status, stdout, stderr),
                                   expected, native=native)


if __name__ == "__main__":
    unittest.main()
