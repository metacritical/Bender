"""Exercise the comparison gate with the real Bender assembler and SBCL.

Run: python3 -B bench/bytecode-coverage/peer-tests.py
AI-authored by OpenAI GPT-6.2 Astra.
"""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import peers

BENDER = str(Path(os.environ.get("BENDER", peers.ROOT / "build/bender")).resolve())
SBCL = shutil.which("sbcl")


def row(name, code, arity=0, slots=1, **rest):
    return dict(source="fixture.ben", id=name, name=name, arity=arity, slots=slots,
                constants=[], instructions=code) | rest


def number(value):
    return {"type": "number", "value": value, "binary64": struct.pack(">d", value).hex()}


class Peers(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def run_rows(self, rows, **kwargs):
        path = self.root / "definitions.jsonl"
        path.write_text("".join(json.dumps(r) + "\n" for r in rows))
        summary = peers.run(path, self.root / "out", BENDER, SBCL, **kwargs)
        records = [json.loads(line) for line in (self.root / "out/peers.jsonl").read_text().splitlines()]
        self.assertEqual(len(rows), len(records))
        self.assertEqual(len(rows), sum(summary["statuses"].values()))
        return records

    def test_benchmark_compiler_capture(self):
        paths = []
        for directory in ("aot-loops", "array-length"):
            source = f"bench/{directory}/loops.ben"
            definitions = self.root / (directory + ".jsonl")
            subprocess.run([BENDER, str(peers.HERE / "benchmark-dump.ben"), source, definitions,
                            self.root / (directory + ".events"), "1", "1"],
                           cwd=peers.ROOT, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           timeout=15, env={**os.environ, "BENDER_NO_PROFILE": "1"})
            paths.extend(json.loads(line) for line in definitions.read_text().splitlines())
        rows = self.run_rows(paths)
        successes = [r for r in rows if r["status"] == "matched"]
        for name in ("reduction", "midpoint", "swap", "array-sum", "array-dot", "array-scaled-sum"):
            r, = [r for r in successes if r["name"] == name]
            self.assertTrue((self.root / "out" / r["listing"]).read_text().startswith("; disassembly"))
            self.assertGreater(r["native_bytes"], 0)
            self.assertGreaterEqual(len(r["cases"]), 5)
            self.assertGreater(max(c["bender_steps"] for c in r["cases"]), 12)
        self.assertTrue(any(r["status"] == "refused" for r in rows))

    def test_compiler_reserved_nil_slot(self):
        good, wrong_word, wrong_frame = self.run_rows([
            row("inert", [["retn"]], words=[4]),
            row("changed", [["retn"]], words=[5]),
            row("extra-slot", [["retn"]], slots=2, words=[4])])
        self.assertEqual("matched", good["status"])
        self.assertEqual({"type": "nil"}, good["cases"][0]["bender"])
        self.assertIn("raw words differ", wrong_word["reason"]["bender"])
        self.assertIn("captured slot count", wrong_frame["reason"]["bender"])

    def test_keyword_destructuring(self):
        # The key register can be overwritten by a read or an integer.
        # AI-authored by OpenAI GPT-6.3 Astra.
        keys = [{"type": "keyword", "value": s} for s in ("vx", 'x") (error "unexpected")')]
        tables, arrays = self.run_rows([
            row("fields", [["ldc", 1, 0], ["in", 1, 0, 1], ["ldc", 2, 1], ["in", 2, 0, 2],
                           ["sub", 0, 1, 2], ["ret", 0]], 1, 3, constants=keys),
            row("overwrite", [["ldc", 1, 0], ["ldi", 1, 0], ["in", 0, 0, 1], ["ret", 0]],
                1, 2, constants=keys)])
        self.assertEqual(["matched", "matched"], [tables["status"], arrays["status"]])
        self.assertEqual(number(-2), tables["cases"][0]["bender"])
        self.assertEqual(number(1), arrays["cases"][0]["sbcl"])

    def test_literals_branches_and_operand_direction(self):
        constants = [-0.0, {"type": "keyword", "value": {"type": "string", "encoding": "hex",
                                                          "value": "ff0a00"}},
                     '") (bogus-form) (']
        literal_rows = [row(f"literal-{i}", [["ldc", 0, i], ["ret", 0]], constants=constants)
                        for i in range(len(constants))]
        rows = self.run_rows(literal_rows + [
            row("far", [["ldi", 0, -32768], ["movf", 0, 1], ["addim", 1, 1, -128], ["ret", 1]],
                slots=2),
            row("false-or-nil", [["jmpni", 0, 4], ["jmpno", 0, 2], ["ret", 0], ["retn"],
                                 ["ldf", 0], ["ret", 0]], arity=1),
            row("bit", [["ldi", 0, -1], ["bandim", 0, 0, 255], ["slim", 0, 0, 24], ["ret", 0]]),
        ])
        self.assertEqual(["matched"] * len(rows), [r["status"] for r in rows], rows)
        self.assertEqual(number(-0.0), rows[0]["cases"][0]["bender"])
        self.assertEqual({"type": "keyword", "bytes": "ff0a00"}, rows[1]["cases"][0]["bender"])
        self.assertEqual(number(-32896), rows[3]["cases"][0]["bender"])
        self.assertEqual([{"type": "boolean", "value": False}, {"type": "nil"},
                          {"type": "boolean", "value": True}],
                         [c["sbcl"] for c in rows[4]["cases"][-3:]])
        self.assertEqual(number(-16777216), rows[5]["cases"][0]["bender"])

    def test_refusals_bound_and_roundtrip(self):
        identity = [["ret", 0]]
        rows = self.run_rows([
            row("capture", identity, 1, environments=[0]),
            row("call", [["call1", 0, 0, 0], ["ret", 0]], 1),
            row("opaque", identity, 1, constants=[{"type": "cfunction", "description": "x"}]),
            row("global", [["ldu", 0, 0, 0], ["ret", 0]], 1),
            row("vararg", identity, 1, max_arity=10),
            row("bad-target", [["jmp", 1]]),
            row("loop", [["jmp", 0]], slots=0),
            row("wrong-words", identity, 1, words=[4]),
            row("working-sibling", identity, 1),
        ], steps=10)
        self.assertEqual(["refused"] * 6, [r["status"] for r in rows[:6]])
        self.assertEqual("execution-failed", rows[6]["status"])
        self.assertEqual({"error": "step-limit"}, rows[6]["cases"][0]["bender"])
        self.assertEqual({"error": "timeout"}, rows[6]["cases"][0]["sbcl"])
        self.assertEqual("execution-failed", rows[7]["status"])
        self.assertIn("raw words differ", rows[7]["reason"]["bender"])
        self.assertEqual("matched", rows[8]["status"])

    def test_sequence_kinds_special_flags_and_infinity(self):
        const = {"type": "tuple", "syntax": "brackets", "items": [False, "x"]}
        rows = self.run_rows([
            row("construct", [["ldc", 0, 0], ["push", 0], ["mktup", 1], ["ret", 1]],
                slots=2, constants=[const]),
            row("array", [["push", 0], ["mkarr", 0], ["ret", 0]], 1),
            row("inf", [["ldi", 0, -1], ["divim", 0, 0, 0], ["ret", 0]]),
            row("intrinsic", [["retn"]], flags=3),
            row("mkbtp", [["push", 0], ["mkbtp", 0], ["ret", 0]], 1),
        ])
        self.assertEqual(["matched"] * 3 + ["refused", "matched"], [r["status"] for r in rows])
        tup = rows[0]["cases"][0]["bender"]
        self.assertEqual("parens", tup["syntax"])
        inner, = tup["values"]
        self.assertEqual({"type": "tuple", "syntax": "brackets", "values": [
            {"type": "boolean", "value": False}, {"type": "string", "bytes": "78"}]}, inner)
        self.assertEqual({"type": "array", "values": [number(1)]}, rows[1]["cases"][0]["sbcl"])
        self.assertEqual("-inf", rows[2]["cases"][0]["sbcl"]["value"])
        self.assertEqual("brackets", rows[4]["cases"][0]["bender"]["syntax"])

    def test_mismatch_is_not_a_match(self):
        # Deliberately invert one operation to test the gate, never the oracle.
        with patch.dict(peers.translation.BINARY, {"sub": "+"}):
            r, = self.run_rows([row("mutant", [["subim", 0, 0, 2], ["ret", 0]], 1)])
        self.assertEqual("mismatch", r["status"])
        self.assertTrue(all(c["status"] == "mismatch" for c in r["cases"]))


if __name__ == "__main__":
    unittest.main(verbosity=2)
