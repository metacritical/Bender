#!/usr/bin/env python3
"""AI-authored fail-closed tests for the captured-state opcode exception."""
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location(
    "allowlist", Path(__file__).with_name("native-executor-allowlist.py"))
allowlist = importlib.util.module_from_spec(spec)
spec.loader.exec_module(allowlist)


class CapturedStateGuardTest(unittest.TestCase):
    def setUp(self):
        self.source = allowlist.VERIFIER.read_text()
        self.assembler = allowlist.ASSEMBLER.read_text()
        self.guard = "if (i != 7 || !bender_native_captured_state_matches(d, n)) return 0;"
        self.assertEqual(self.source.count(self.guard), 1)

    def test_exact_guard_is_not_loop_admission(self):
        for contract in (False, True):
            self.assertNotIn("setu", allowlist.verifier_opcodes(
                self.source, self.assembler, contract=contract))

    def test_mutated_guards_are_rejected(self):
        for replacement in ("", "if (i != 7) return 0;",
                            "if (!bender_native_captured_state_matches(d, n)) return 0;",
                            "if (i != 8 || !bender_native_captured_state_matches(d, n)) return 0;",
                            "if (i != 7 && !bender_native_captured_state_matches(d, n)) return 0;"):
            with self.subTest(replacement=replacement), self.assertRaises(ValueError):
                allowlist.verifier_opcodes(self.source.replace(self.guard, replacement), self.assembler)

    def test_fallthrough_and_extra_body_are_rejected(self):
        for source in (
                self.source.replace("last = NULL;", ""),
                self.source.replace("break;\n            case JOP_SET_UPVALUE:",
                                    "\n            case JOP_SET_UPVALUE:"),
                self.source.replace("break;\n            case JOP_SET_UPVALUE:",
                                    "if (0) break;\n            case JOP_SET_UPVALUE:"),
                self.source.replace(self.guard, self.guard + " n->length = 0;")):
            self.assertNotEqual(source, self.source)
            with self.assertRaises(ValueError):
                allowlist.verifier_opcodes(source, self.assembler)

    def test_assembler_remap_is_rejected(self):
        mutated = self.assembler.replace('{"setu", JOP_SET_UPVALUE}',
                                         '{"wrong", JOP_SET_UPVALUE}')
        self.assertNotEqual(mutated, self.assembler)
        with self.assertRaises(ValueError):
            allowlist.verifier_opcodes(self.source, mutated)

    def test_extra_verifier_only_opcode_is_detected(self):
        from unittest.mock import patch
        emitted = allowlist.emitter_opcodes(allowlist.EMITTER.read_text())
        verified = allowlist.verifier_opcodes(self.source, self.assembler)
        flagged = allowlist.verifier_opcodes(self.source, self.assembler, contract=True)
        with patch.object(allowlist, "emitter_opcodes", return_value=emitted), \
             patch.object(allowlist, "verifier_opcodes", side_effect=[verified | {"extra"}, flagged | {"extra"}]):
            self.assertEqual(allowlist.main(), 1)

    def test_grouped_or_duplicate_case_is_rejected(self):
        for label in ("case JOP_SET_UPVALUE:", "case JOP_LOAD_SELF:"):
            self.assertEqual(self.source.count(label), 1)
            for replacement in ("case JOP_NOOP: " + label, label + " " + label):
                with self.subTest(replacement=replacement), self.assertRaises(ValueError):
                    allowlist.verifier_opcodes(self.source.replace(label, replacement), self.assembler)


class VmSelfGuardTest(unittest.TestCase):
    """AI-authored: LOAD_SELF is admitted only for VM-self descriptors."""

    def setUp(self):
        self.source = allowlist.VERIFIER.read_text()
        self.assembler = allowlist.ASSEMBLER.read_text()
        self.cond = ("i != 0 || d->environments_length ||\n"
                     "                        !(bender_native_array_scan_vm_self(n) || "
                     "bender_native_rec_vm_self(n))")
        self.assertEqual(self.source.count(self.cond), 1)

    def test_exact_guard_is_not_loop_admission(self):
        for contract in (False, True):
            self.assertNotIn("lds", allowlist.verifier_opcodes(
                self.source, self.assembler, contract=contract))

    def test_mutated_guards_are_rejected(self):
        for replacement in ("i != 0", "d->environments_length",
                            "i != 1 || d->environments_length || !(bender_native_array_scan_vm_self(n) || bender_native_rec_vm_self(n))",
                            "i != 0 || !(bender_native_array_scan_vm_self(n) || bender_native_rec_vm_self(n))",
                            "i != 0 || d->environments_length || !(1 || bender_native_rec_vm_self(n))",
                            "i != 0 && d->environments_length || !(bender_native_array_scan_vm_self(n) || bender_native_rec_vm_self(n))"):
            with self.subTest(replacement=replacement), self.assertRaises(ValueError):
                allowlist.verifier_opcodes(self.source.replace(self.cond, replacement), self.assembler)

    def test_fallthrough_into_load_self_is_rejected(self):
        source = self.source.replace("case JOP_LOAD_SELF:",
                                     "case JOP_NOOP: last = NULL;\n            case JOP_LOAD_SELF:")
        source = source.replace("case JOP_NOOP: case JOP_RETURN:", "case JOP_RETURN:")
        self.assertNotEqual(source, self.source)
        with self.assertRaises(ValueError):
            allowlist.verifier_opcodes(source, self.assembler)

    def test_assembler_remap_is_rejected(self):
        mutated = self.assembler.replace('{"lds", JOP_LOAD_SELF}', '{"wrong", JOP_LOAD_SELF}')
        self.assertNotEqual(mutated, self.assembler)
        with self.assertRaises(ValueError):
            allowlist.verifier_opcodes(self.source, mutated)


class EmitterLocationTest(unittest.TestCase):
    """AI-authored: the checked policy must be the one the emitter uses."""

    def test_driver_must_import_policy(self):
        driver = allowlist.DRIVER.read_text()
        source = allowlist.EMITTER.read_text()
        allowlist.emitter_opcodes(source, driver)
        for mutated in (driver.replace('(import ./loop-executor-plan :prefix "" :export true)', ""),
                        driver + "\n(defn- allowed-op? [op] true)\n",
                        driver + "\n(defn base-eligible? [d] true)\n"):
            self.assertNotEqual(mutated, driver)
            with self.subTest(), self.assertRaises(ValueError):
                allowlist.emitter_opcodes(source, mutated)


if __name__ == "__main__":
    unittest.main()
