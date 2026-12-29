"""AI-authored attribution checks for speculative conversion comparisons."""
from contextlib import ExitStack
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import wpo_range_guards as bench
from wpo_range_guards import compare, compare_helpers, compare_decoders


HELPER = (bench.ROOT / bench.INTEGER).read_bytes().split(b"(def decode-helper\n", 1)[1].split(b"``", 2)[1] + b"\n"
OLD_GUARD = b"!nxls_spec_integral_(nxls_d2_) || !nxls_inrange_(nxls_d2_, -3.0, 9.0, 1, &nxls_d2_l)"
NEW_GUARD = b"!nxls_decode_(nxls_d2_, -3, 9, 1, -3.0, &nxls_d2_l)"
SHIFT_HELPER = b"#ifndef NXLS_SPEC_INTEGRAL\nbody shift\n#endif\n"
ARMS = ("shift", "decode")
SMALL, LARGE = 7, 10


def probe_line(tag, active, refused=0, generic=0):
    return f"loop-strip-spec-probe {tag} active={active} range-refused={refused} generic-active={generic}\n".encode()


def reports(active, other=1, refused=0):
    return probe_line("nxls_nx_1_2", active, refused) + probe_line("nxls_nx_3_4", other)


def image(guard, prelude):
    reporters = b"".join(
        b'  fprintf(stderr, "loop-strip-spec-probe ' + tag +
        b' active=%lu range-refused=%lu generic-active=%lu\\n", counters);\n'
        for tag in (b"nxls_nx_1_2", b"nxls_nx_3_4")
    )
    return prelude + reporters + b"".join(
        b"static __attribute__((noinline)) NXLS_STRICT_FP int32_t " + f +
        b"(Bender *s, BenderFuncDef *d) {\n"
        b"if (" + guard + b") {\n"
        b"#ifdef BENDER_NATIVE_LOOP_STRIP_PROBE\nnxls_nx_1_2_spec_probe_[1]++;\n#endif\n"
        b"return 0;\n}\n#undef NXLS_BYTES\n}\n"
        for f in (b"nxls_nx_1_2_c", b"nxls_nx_1_2")
    )


CODES = dict(shift=image(OLD_GUARD, SHIFT_HELPER),
             decode=image(NEW_GUARD, SHIFT_HELPER + HELPER))


class RangeGuardTests(unittest.TestCase):
    mask = b"#ifndef NXLS_SPEC_INTEGRAL\nbody mask\n#endif\n"
    shift = mask.replace(b"mask", b"shift")
    bare = b"if (!nxls_inrange_(nxls_d2_, 0, 9, 0, &i)) break;\n"
    guarded = bare.replace(b"if (", b"if (!nxls_spec_integral_(nxls_d2_) || ")

    def test_attribution(self):
        self.assertEqual(compare(self.bare, self.mask + self.guarded), 1)
        self.assertEqual(compare_helpers((self.mask + self.guarded) * 2,
                                         (self.shift + self.guarded) * 2), 2)
        self.assertEqual(compare_helpers(b"unchanged", b"unchanged"), 0)

    def test_reject_mixed_controls(self):
        before = self.mask + self.guarded
        after = self.shift + self.guarded
        for bad in (before, after + b"extra", self.shift + self.bare, self.guarded,
                    after.replace(b"d2_", b"d3_", 1), after + self.mask):
            with self.assertRaises(ValueError):
                compare_helpers(before, bad)
        for bad in (self.mask + self.bare, after + b"extra", after.replace(b"d2_", b"d3_", 1)):
            with self.assertRaises(ValueError):
                compare(self.bare, bad)

    def test_decode_attribution(self):
        old = self.shift + b"if (" + OLD_GUARD + b") break;\n"
        new = self.shift + HELPER + b"if (" + NEW_GUARD + b") break;\n"
        self.assertEqual(compare_decoders(old * 2, new * 2), 2)
        for bad in (new.replace(b"9,", b"8,"), new.replace(b"-3.0", b"3.0"),
                    new.replace(b", 1, -3.0", b", 0, -3.0"), new.replace(b"d2_l", b"d4_l"),
                    new.replace(HELPER, b""), new.replace(b"*out = lo;", b"*out = 0;"),
                    new + b"extra"):
            with self.assertRaises(ValueError):
                compare_decoders(old, bad)

    def test_probe_attributes_both_sizes_to_the_guard_functions(self):
        self.assertEqual(compare_decoders(*CODES.values()), 2)
        evidence = bench.verify_decode_probes(CODES, 2, {
            SMALL: dict.fromkeys(ARMS, reports(3)),
            LARGE: dict.fromkeys(ARMS, reports(23)),
        })
        self.assertEqual(evidence["guard_functions"], {"nxls_nx_1_2": 1, "nxls_nx_1_2_c": 1})
        self.assertEqual(evidence["counts"][LARGE]["decode"]["nxls_nx_1_2"], [23, 0, 0])

    def test_only_activity_in_a_changed_strip_counts(self):
        for size in (SMALL, LARGE):
            with self.subTest(size=size), self.assertRaisesRegex(ValueError, f"N={size}: no active"):
                diagnostics = {n: dict.fromkeys(ARMS, reports(3)) for n in (SMALL, LARGE)}
                diagnostics[size] = dict.fromkeys(ARMS, reports(0, other=888, refused=3))
                bench.verify_decode_probes(CODES, 2, diagnostics)

    def test_reject_swapped_guard_counter_even_when_both_arms_match(self):
        codes = {arm: data.replace(b"nxls_nx_1_2_spec_probe_[1]", b"nxls_nx_3_4_spec_probe_[1]")
                 for arm, data in CODES.items()}
        self.assertEqual(compare_decoders(*codes.values()), 2)
        with self.assertRaisesRegex(ValueError, "wrong guard counter"):
            bench.verify_decode_probes(codes, 2, {})

    def test_reject_bad_counter_rows(self):
        valid = reports(3)
        for label, bad in (
            ("diverged", reports(4)),
            ("diverged", reports(3, refused=1)),
            ("missing or unexpected", probe_line("nxls_nx_3_4", 3)),
            ("missing or unexpected", valid + probe_line("nxls_nx_5_6", 1)),
            ("duplicate", valid + valid),
            ("malformed", valid.replace(b"active=3", b"active=bogus")),
        ):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, label):
                bench.verify_decode_probes(CODES, 2, {LARGE: dict(shift=valid, decode=bad)})


class RangeGuardRunTests(unittest.TestCase):
    def setUp(self):
        contexts = ExitStack()
        self.addCleanup(contexts.close)
        self.root = Path(contexts.enter_context(TemporaryDirectory()))
        self.game = self.root / "game"
        self.out = self.root / "output"
        (self.game / "expected/perf").mkdir(parents=True)
        (self.game / "fannkuch.ben").write_bytes(b"fake workload")
        (self.game / f"expected/fannkuch.{SMALL}.out").write_bytes(b"small")
        (self.game / f"expected/perf/fannkuch.{LARGE}.out").write_bytes(b"large")
        for arm in ARMS:
            for tool in (bench.EMITTER, bench.INTEGER):
                path = self.out / arm / tool
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"tool")
        self.env = bench.benchmark_env({
            "CC": "test-cc",
            "WPO_MACHINE_CLIBS": '-framework Metal "-L/path with spaces" -lm',
            "WPO_MACHINE_OTHER": "discarded",
            "BENDER_WPO_RANGE_DECODE": "discarded",
        })
        self.calls = []
        self.run_process = contexts.enter_context(patch.object(bench.subprocess, "run", side_effect=self.process))
        contexts.enter_context(patch.object(bench, "GAME", self.game))
        contexts.enter_context(patch("builtins.print"))

    def process(self, command, *, cwd, env, **kwargs):
        self.calls.append(command)
        if command[0] == bench.CLI:
            arm = command[-1].name
            self.assertEqual(env["TEST_ARM"], arm)
            paths = bench.artifacts(cwd, arm)
            paths["native"].parent.mkdir()
            paths["native"].write_bytes(CODES[arm])
            paths["binary"].write_text(arm)
            paths["launcher"].write_text(f"launcher for {arm}")
            return subprocess.CompletedProcess(command, 0)
        if command[0] == "test-cc":
            exe = command[-1]
            arm = exe.name.removesuffix("-probe")
            paths = bench.artifacts(cwd, arm)
            self.assertEqual(command[-8:], [
                paths["native"], bench.ROOT / "build/libbender.a",
                "-framework", "Metal", "-L/path with spaces", "-lm", "-o", exe,
            ])
            self.assertIn(paths["launcher"], command)
            self.assertIn("-DBENDER_NATIVE_LOOP_STRIP_PROBE", command)
            self.assertNotIn("WPO_MACHINE_OTHER", env)
            self.assertNotIn("BENDER_WPO_RANGE_DECODE", env)
            exe.write_text("probe for " + arm)
            return subprocess.CompletedProcess(command, 0)
        size = int(command[1])
        stdout = b"small" if size == SMALL else b"large"
        stderr = reports(size) if command[0].name.endswith("-probe") else b""
        return subprocess.CompletedProcess(command, 0, stdout, stderr)

    def measure(self, **kwargs):
        return bench.run(self.out, "fannkuch", self.env, "revision", ARMS, compare_decoders,
                         arm_settings={arm: {"TEST_ARM": arm} for arm in ARMS}, **kwargs)

    def test_relinks_once_per_arm_and_qualifies_small_and_timed_size(self):
        report = self.measure(verify_probes=bench.verify_decode_probes)
        self.assertEqual([command[0] for command in self.calls].count("test-cc"), 2)
        probe_runs = [(command[0].name, int(command[1])) for command in self.calls
                      if isinstance(command[0], Path) and command[0].name.endswith("-probe")]
        self.assertEqual(probe_runs, [(arm + "-probe", n) for arm in ARMS for n in (SMALL, LARGE)])
        self.assertEqual(list(report["probe_checks"]["counts"]), [SMALL, LARGE])
        self.assertTrue(all(sample["n"] == LARGE for sample in report["samples"]))
        self.assertEqual(len(report["samples"]), 24)

    def test_optional_probes_leave_legacy_timing_order(self):
        report = self.measure()
        self.assertNotIn("probes", report)
        self.assertNotIn("test-cc", [command[0] for command in self.calls])
        self.assertEqual([sample["arm"] for sample in report["samples"][:4]], ["shift", "decode", "decode", "shift"])

    def assert_no_timing(self):
        work = self.out / "fannkuch"
        for arm in ARMS:
            launches = [cmd[1] for cmd in self.calls if cmd[0] == work / arm]
            self.assertEqual(launches, [str(SMALL), str(SMALL), str(LARGE)])

    def test_large_probe_without_changed_guard_execution_prevents_timing(self):
        def inactive(command, **kwargs):
            result = self.process(command, **kwargs)
            if str(command[0]).endswith("-probe") and command[1] == str(LARGE):
                result.stderr = reports(0, other=888)
            return result

        self.run_process.side_effect = inactive
        with self.assertRaisesRegex(ValueError, f"N={LARGE}: no active"):
            self.measure(verify_probes=bench.verify_decode_probes)
        self.assert_no_timing()

    def test_probe_failure_with_valid_output_and_counters_prevents_timing(self):
        def fail(command, **kwargs):
            result = self.process(command, **kwargs)
            if str(command[0]).endswith("-probe") and command[1] == str(LARGE):
                result.returncode = 1
            return result

        self.run_process.side_effect = fail
        with self.assertRaises(subprocess.CalledProcessError):
            self.measure(verify_probes=bench.verify_decode_probes)
        self.assert_no_timing()

    def test_replacing_the_launcher_before_relink_prevents_timing(self):
        def swap(command, **kwargs):
            result = self.process(command, **kwargs)
            if command[0] == bench.CLI and command[-1].name == "decode":
                bench.artifacts(kwargs["cwd"], "shift")["launcher"].write_bytes(b"wrong launcher")
            return result

        self.run_process.side_effect = swap
        with self.assertRaisesRegex(ValueError, "build artifact changed"):
            self.measure(verify_probes=bench.verify_decode_probes)
        self.assert_no_timing()

    def test_probe_rejects_a_replaced_timed_artifact(self):
        work = self.out / "fannkuch"
        work.mkdir()
        for key, path in bench.artifacts(work, "shift").items():
            path.parent.mkdir(exist_ok=True)
            path.write_text(key)
        paths = bench.artifacts(work, "shift")
        build = {key: bench.digest(path) for key, path in paths.items()}
        for path in paths.values():
            with self.subTest(path=path):
                original = path.read_bytes()
                path.write_bytes(b"substitute")
                with self.assertRaisesRegex(ValueError, "build artifact changed"):
                    bench.probe(work, "shift", {}, self.env, build)
                path.write_bytes(original)
        self.run_process.assert_not_called()


if __name__ == "__main__":
    unittest.main()
