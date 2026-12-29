"""AI-authored receipt checks: python3 -B -m unittest discover -s bench -p test_wpo_machine_strips.py."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from wpo_machine_strips import OPCODES, main, probe_plan, probe_receipt, selected_strips


OPS = ("JOP_ADD", "JOP_LOAD_INTEGER", "JOP_MULTIPLY_NUM", "JOP_RETURN", "JOP_RETURN_NIL",
       "JOP_TAILCALL", "JOP_DIVIDE_IMMEDIATE")
WORDS = tuple(256 + OPCODES.index(op) for op in OPS)


def build(definitions, selections):
    log = "".join(f"def {ident} {name} arity 1 slots 2 instrs {len(WORDS)}\n"
                  for ident, name in definitions)
    log = (log + selections).encode()
    code = "".join(
        f"static const uint32_t nx_{ident}_words[] = {{{','.join(map(str, WORDS))}}};\n"
        for ident, _ in definitions
    ).encode()
    return probe_plan(selected_strips(log), log, code)


class MachineStripReceipt(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.profile = Path(folder.name) / "probe.json"
        self.profile.write_text("{}")
        self.sidecar = self.profile.with_name("probe.json.sites.json")
        self.source = Path(folder.name) / "game.ben"
        self.advance = build([(3, "advance")], "wpo-machine-strip 3 advance header=0 pc=0 resume=3\n")
        self.mandel = build([(1, "mandel-iter"), (2, "other")],
                            "wpo-machine-helper nx_hb_1 mandel-iter pc=0 resume=3\n"
                            "wpo-machine-strip 1 mandel-iter header=0 pc=0 resume=3\n"
                            "wpo-machine-helper nx_hb_2 other pc=0 resume=3\n")

    def site(self, name, pc=0, **overrides):
        return dict({
            "source": str(self.source), "name": name, "line": 42, "column": 10,
            "pc": pc, "word": WORDS[pc], "words": len(WORDS), "op": OPS[pc],
            "strip_ops": 0, "helper_ops": 0, "machine_misses": 0,
        }, **overrides)

    def receipt(self, workload, build_plan, *sites):
        self.sidecar.write_text(json.dumps(dict(schema=1, dropped=0, truncated=0, sites=sites)))
        return probe_receipt(self.profile, workload, self.source, *build_plan)

    def test_strip_counts_and_definition_identity(self):
        result = self.receipt("nbody", self.advance,
                              self.site("advance", strip_ops=4),
                              self.site("advance", 2, strip_ops=3),
                              self.site("advance", 3))
        self.assertEqual(result["strip_ops"], 7)
        self.assertEqual(result["helper_returns"], 0)
        self.assertEqual([r["definition_id"] for r in result["strip_sites"]], ["3", "3"])

    def test_mandelbrot_helper_arithmetic_and_completed_callee(self):
        for pc in (3, 4, 5):
            with self.subTest(op=OPS[pc]):
                result = self.receipt("mandelbrot", self.mandel,
                                      self.site("mandel-iter", helper_ops=4),
                                      self.site("mandel-iter", pc, helper_returns=2))
                self.assertEqual(result["helper_ops"], 4)
                self.assertEqual(result["helper_returns"], 2)
                self.assertEqual(result["helper_return_sites"][0]["definition_id"], "1")

    def test_literal_and_unplanned_arithmetic_pc_are_rejected(self):
        for pc in (1, 6):
            with self.subTest(op=OPS[pc]), self.assertRaisesRegex(RuntimeError, "unexpected strip_ops"):
                self.receipt("nbody", self.advance, self.site("advance", pc, strip_ops=1))
        with self.assertRaisesRegex(RuntimeError, "opcode does not match"):
            self.receipt("nbody", self.advance,
                         self.site("advance", 1, strip_ops=1, op="JOP_ADD"))

    def test_hot_pc_must_use_required_backend(self):
        with self.assertRaisesRegex(RuntimeError, "missing hot helper_ops arithmetic"):
            self.receipt("mandelbrot", self.mandel,
                         self.site("mandel-iter", strip_ops=1), self.site("mandel-iter", 3, helper_returns=1))
        both = build([(3, "advance")], "wpo-machine-strip 3 advance header=0 pc=0 resume=3\n"
                     "wpo-machine-helper nx_hb_3 advance pc=0 resume=3\n")
        with self.assertRaisesRegex(RuntimeError, "missing hot strip_ops arithmetic"):
            self.receipt("nbody", both, self.site("advance", helper_ops=1))

    def test_spectralnorm_requires_both_hot_definitions(self):
        plan = build([(2, "Au"), (3, "Atu")], "wpo-machine-strip 2 Au header=0 pc=0 resume=3\n"
                     "wpo-machine-strip 3 Atu header=0 pc=0 resume=3\n")
        au = self.site("Au", strip_ops=2)
        result = self.receipt("spectralnorm", plan, au, self.site("Atu", strip_ops=3))
        self.assertEqual(result["strip_ops"], 5)
        with self.assertRaisesRegex(RuntimeError, "missing hot strip_ops arithmetic in .*Atu"):
            self.receipt("spectralnorm", plan, au)

    def test_mandelbrot_needs_returns_from_hot_callee(self):
        hit = self.site("mandel-iter", helper_ops=1)
        for rows in ((), (self.site("mandel-iter", 3),), (self.site("mandel-iter", 3, helper_returns=0),),
                     (self.site("other", 3, helper_returns=1),)):
            with self.subTest(rows=rows), self.assertRaisesRegex(RuntimeError, "missing hot helper_returns"):
                self.receipt("mandelbrot", self.mandel, hit, *rows)
        with self.assertRaisesRegex(RuntimeError, "unexpected helper_returns PC"):
            self.receipt("mandelbrot", self.mandel, self.site("mandel-iter", helper_ops=1, helper_returns=1))
        for count in (-1, True, "1"):
            with self.subTest(count=count), self.assertRaisesRegex(RuntimeError, "invalid helper_returns"):
                self.receipt("mandelbrot", self.mandel, hit, self.site("mandel-iter", 3, helper_returns=count))

    def test_rejects_ambiguous_definition_or_wrong_build_id(self):
        selection = "wpo-machine-strip 3 advance header=0 pc=0 resume=3\n"
        for definitions in ([(4, "advance")], [(3, "advance"), (4, "advance")]):
            with self.subTest(definitions=definitions), self.assertRaisesRegex(RuntimeError, "build definition"):
                build(definitions, selection)

    def test_rejects_mismatched_source_or_bytecode(self):
        for overrides, message in (
            ({"source": str(self.source.parent / "elsewhere" / self.source.name)}, "wrong source"),
            ({"words": len(WORDS) + 1}, "PC does not match"),
            ({"word": WORDS[0] + 256}, "PC does not match"),
            ({"words": 0}, "invalid original PC"),
        ):
            with self.subTest(overrides=overrides), self.assertRaisesRegex(RuntimeError, message):
                self.receipt("nbody", self.advance, self.site("advance", strip_ops=1, **overrides))
        with self.assertRaisesRegex(RuntimeError, "ambiguous site"):
            self.receipt("nbody", self.advance, self.site("advance", strip_ops=1),
                         self.site("advance", line=98))

    def test_disabled_arm_has_no_backend_counts(self):
        off = build([], "")
        self.assertEqual(self.receipt("mandelbrot", off, self.site("mandel-iter"))["helper_returns"], 0)
        for field, pc in (("strip_ops", 0), ("helper_ops", 0), ("helper_returns", 3)):
            with self.subTest(field=field), self.assertRaisesRegex(RuntimeError, "unplanned machine definition"):
                self.receipt("mandelbrot", off, self.site("mandel-iter", pc, **{field: 1}))

    def test_large_flag_still_reaches_measure(self):
        with patch("wpo_machine_strips.measure") as measure:
            main(["--out", str(self.profile.parent), "--large"])
        measure.assert_called_once_with(self.profile.parent.resolve(), False, True)


if __name__ == "__main__":
    unittest.main()
