"""AI-authored offline tests for array transfer benchmark evidence."""

from collections import Counter
from contextlib import redirect_stdout
import csv
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import wpo_array_transfer as transfer
from wpo_spec_report import export


BENDER = "/checkout/build/bender"
CC = "/usr/bin/cc"
REVISION = "34d637227767321c737b9dd58dfd53d71029c8dc"
COUNTS = {"7": 35_280, "10": 36_288_000}
EXPECTED = {str(n): path.read_bytes() for n, path in zip(transfer.SIZES, transfer.EXPECTED)}


class ArrayTransferEvidenceTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.out = Path(temporary.name)
        self.work = self.out / "storage/fannkuch"
        self.work.parent.mkdir()
        self.csv_path = self.out / "results.csv"
        self.calls = []
        self.build_receipt = dict(
            revision=REVISION, compiler="2.0.0-34d637227",
            sha256={name: key * 64 for key, name in zip("abc", transfer.TOOLCHAIN)},
            commands=[["make", "NATIVE_EXECUTORS=1", "clean"],
                      ["make", "NATIVE_EXECUTORS=1", "-j6", "all"],
                      ["make", "NATIVE_EXECUTORS=1", "test-wpo-array-transfer"],
                      ["make", "NATIVE_EXECUTORS=1", "bench-wpo-storage",
                       'ARGS=--out "$$SPEC_RESULTS/storage" --array-transfer']],
        )
        self.record = dict(revision=REVISION, compiler=self.build_receipt["compiler"],
                           sha256=self.build_receipt["sha256"]["bender"], platform="offline",
                           cc="fake cc version", bender_path=BENDER, cc_path=CC,
                           build_inputs=self.build_receipt["sha256"].copy(), workloads={})

    def fake_subprocess(self, argv, *, env, cwd, stdin, capture_output, timeout):
        self.calls.append(argv)
        self.assertEqual(cwd, self.work)
        self.assertEqual(stdin, subprocess.DEVNULL)
        self.assertEqual(env["BENDER_NO_PROFILE"], "1")
        self.assertEqual(env["XDG_CACHE_HOME"], str(self.work / "cache"))
        self.assertTrue((self.work / "cache").is_dir())
        self.assertNotIn("BENDER_WPO_ARRAY_INDUCTION", env)
        if argv[0].startswith("./"):
            arm, n = argv[0][2:], argv[1]
            self.assertNotIn("BENDER_WPO_ARRAY_TRANSFER", env)
            stderr = f"array-transfer: copied={COUNTS[n]}\n".encode() if arm == "on-probe" else b""
            return subprocess.CompletedProcess(argv, 0, EXPECTED[n], stderr)

        arm = argv[argv.index("-o") + 1]
        mode = arm.removesuffix("-probe")
        self.assertEqual("-DBENDER_WPO_ARRAY_TRANSFER_PROBE" in argv, arm.endswith("-probe"))
        if arm != "c":
            self.assertEqual(env["BENDER_WPO_ARRAY_TRANSFER"], "1" if mode == "on" else "0")
            self.assertEqual(env["BENDER_WPO_PGO"], "0" if mode == "native" else "1")
            self.assertIn("--no-auto-pgo", argv)
            self.assertIn("--no-jit", argv)
            native = cwd / f"{arm}-native"
            native.mkdir()
            code = b"/* WPO array transfer */\n" if mode == "on" else f"/* {mode} */\n".encode()
            (native / "native.c").write_bytes(code)
        (cwd / arm).write_bytes((mode if arm == "off-probe" else arm).encode())
        return subprocess.CompletedProcess(argv, 0, b"compiled\n", b"")

    def produce(self, verify=False):
        with (patch.dict(os.environ, {"BENDER_WPO_ARRAY_TRANSFER": "1", "BENDER_WPO_ARRAY_INDUCTION": "1"}),
              patch.object(transfer.subprocess, "run", side_effect=self.fake_subprocess),
              redirect_stdout(io.StringIO())):
            self.data = transfer.measure(self.work, verify, BENDER, CC)
        self.record["workloads"]["fannkuch"] = self.data

    def report(self):
        (self.out / "build.json").write_text(json.dumps(self.build_receipt))
        (self.out / "storage/results.json").write_text(json.dumps(self.record))
        with (patch.object(subprocess, "run", side_effect=AssertionError("report must run offline")),
              redirect_stdout(io.StringIO())):
            export(self.out, self.csv_path, array_transfer=True)

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            self.report()
        self.assertFalse(self.csv_path.exists())

    def rewrite(self, filename, contents):
        (self.work / filename).write_bytes(contents)
        return transfer.sha256(contents)

    def test_export_canonical_execution_and_balanced_launches(self):
        self.produce()
        self.report()
        self.assertEqual(len(self.calls), 6 + 4 + 8 * 4 * 2)
        self.assertEqual(self.calls[6:10], [["./off-probe", "7"], ["./on-probe", "7"],
                                            ["./off-probe", "10"], ["./on-probe", "10"]])
        with self.csv_path.open(newline="") as file:
            rows = list(csv.DictReader(file))
        self.assertEqual(len(rows), 64)
        self.assertEqual({row["experiment"] for row in rows}, {"array-transfer-fannkuch"})
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(n, str(pos), arm): 2 for n in EXPECTED for pos in range(1, 5)
                          for arm in ("native", "off", "on", "c")})

    def test_verify_only_runs_correctness_without_timing(self):
        self.produce(verify=True)
        self.assertEqual(len(self.calls), 6 + 4 + 8)
        self.assertEqual(self.data["blocks"], [])
        self.assertEqual({(r["n"], r["arm"]) for r in self.data["checks"]},
                         {(n, arm) for n in (7, 10) for arm in ("native", "off", "on", "c")})
        self.reject("expected eight measured")

    def test_copied_count_must_equal_one_full_execution(self):
        self.produce()
        probe = self.data["probes"][1]
        probe["copied"] *= 2
        probe["stderr"] = self.rewrite("check-on-probe-7.err", b"array-transfer: copied=70560\n")
        self.reject("expected 35280")

    def test_negative_probe_must_not_execute(self):
        self.produce()
        self.data["probes"][2]["stderr"] = self.rewrite("check-off-probe-10.err", b"array-transfer: copied=1\n")
        self.reject("unexpected array transfer probe stderr")

    def test_probe_format_and_aggregate(self):
        with self.assertRaisesRegex(ValueError, "unexpected array transfer probe stderr"):
            transfer.probe_events(b"array-transfer: copied=0\n", "off-probe", 7, 0)
        with self.assertRaisesRegex(ValueError, "unexpected array transfer probe stderr"):
            transfer.probe_events(b"array-transfer: copied=35280", "on-probe", 7, 1)
        log = b"native_init: registered 2 wrappers\narray-transfer: copied=280\narray-transfer: copied=35000\n"
        self.assertEqual(transfer.probe_events(log, "on-probe", 7, 2), 35_280)

    def test_canonical_timed_output_even_with_updated_hash(self):
        self.produce()
        self.data["blocks"][0][0]["stdout"] = self.rewrite("block-1-native-7.out", EXPECTED["10"])
        self.reject("execution or output mismatch")

    def test_launch_must_match_the_built_arm(self):
        self.produce()
        self.data["blocks"][0][1]["binary"] = self.data["builds"]["on"]["binary"]
        self.reject("unexpected array transfer launch order or binary")

    def test_timing_order_must_match_the_schedule(self):
        self.produce()
        self.data["blocks"][0].reverse()
        self.reject("unexpected array transfer launch order or binary")

    def test_uninstrumented_timed_launch_rejects_traces(self):
        self.produce()
        run = self.data["blocks"][0][3]
        self.assertEqual(run["arm"], "on")
        run["stderr"] = self.rewrite("block-1-on-7.err", b"array-transfer: copied=35280\n")
        self.reject("unexpected stderr")

    def test_rehashed_generated_code_must_still_match_the_probe(self):
        self.produce()
        self.data["builds"]["off-probe"]["native"] = self.rewrite("off-probe-native/native.c", b"/* different */\n")
        self.reject("off: instrumented code differs")

    def test_rehashed_source_must_still_be_canonical(self):
        self.produce()
        digest = self.rewrite("fannkuch.ben", b"(print :edited)\n")
        for arm in transfer.BUILDS:
            if arm != "c":
                self.data["builds"][arm]["source"] = digest
        self.reject("noncanonical Fannkuch source")

    def test_probe_define_in_timed_command_is_rejected(self):
        self.produce()
        self.data["builds"]["on"]["argv"].extend(("--ldflags", transfer.PROBE_FLAG))
        self.reject("wrong array transfer build command or settings")

    def test_build_inputs_must_match_clean_receipt(self):
        self.produce()
        self.record["build_inputs"]["libbender.a"] = "d" * 64
        self.reject("inconsistent array transfer build evidence")

    def test_compiler_paths_must_name_absolute_posix_paths(self):
        self.produce()
        for field, path in (("bender_path", r"C:\checkout\build\bender"),
                            ("bender_path", "/checkout/bin/bender"),
                            ("cc_path", "usr/bin/cc")):
            with self.subTest(field=field, path=path):
                original = self.record[field]
                self.record[field] = path
                self.reject("invalid array transfer compiler paths")
                self.record[field] = original

    def test_binary_and_build_log_artifacts_are_checked(self):
        self.produce()
        for artifact in ("on", "on.log"):
            with self.subTest(artifact=artifact):
                raw = (self.work / artifact).read_bytes()
                self.rewrite(artifact, b"changed")
                self.reject("changed array transfer artifact")
                self.rewrite(artifact, raw)


if __name__ == "__main__":
    unittest.main()
