"""AI-authored offline tests for the canonical Fannkuch array-write capture.

The binary64 result-region cases are AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed full-overwrite cases are AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed induction-bounds cases are AI-authored by OpenAI GPT-6.2 Sol Fast.
The signed exact FP status cases are AI-authored by OpenAI GPT-6.2 Sol Fast.
The nonallocating i32 entry cases are AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
import csv
import io
from itertools import count
import json
import math
import os
from pathlib import Path, PurePosixPath
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import wpo_array_write as bench
from wpo_array_write_entry_cases import I32EntryCases
from wpo_pair_count import AOT_FLAGS, CC_OPTIONS, METAL, NO_TELEMETRY


REVISION = "5d7cd0528f958d6166bdda9fb0a8801eef0fd1c6"
VERSION = "2.0.0-5d7cd0528"
TOOLCHAIN = {name: "a" * 64 for name in bench.transfer.TOOLCHAIN}
GAMES = {n: bench.CANONICAL[f"fannkuch.{n}.expected"][0].read_bytes() for n in bench.SIZES}
ORIGINAL_ROOT = PurePosixPath("/original checkout")
ORIGINAL_OUT = PurePosixPath("/original capture")
CC = "/usr/bin/cc"
OBJDUMP = "/usr/bin/objdump"


class EvidenceTest(I32EntryCases, unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.scratch = Path(temp.name).resolve()
        self.out = self.scratch / "capture"
        self.destination = self.scratch / "verified.csv"
        self.launches = []
        self.i32 = False
        self.shared = False

    def fake_run(self, argv, *, cwd, env, stdin, capture_output, timeout):
        self.assertEqual(cwd, self.out)
        self.assertEqual(stdin, subprocess.DEVNULL)
        self.assertTrue(capture_output)
        self.assertEqual(env["XDG_CACHE_HOME"], str(ORIGINAL_OUT / "cache"))
        self.assertEqual(env["BENDER_NO_PROFILE"], "1")
        self.assertEqual(env["BENDER_NUM_THREADS"], "1")
        self.assertNotIn("BENDER_NATIVE_LOOP_STRIP", env)
        self.assertNotIn("BENDER_WPO_ARRAY_TRANSFER", env)
        self.assertNotIn("BENDER_WPO_LOOP_NUMBERS", env)
        self.assertNotIn("CCC_OVERRIDE_OPTIONS", env)
        write_arms = ("on", "i32", "regions", "full-write", "i32-bounds", "i32-exact", "i32-entry")
        signed_arms = {
            bench.REGIONS: ("on", "i32"),
            bench.FULL_WRITE: ("on", "full-write"),
            bench.I32_BOUNDS: ("on", "i32-bounds"),
            bench.I32_EXACT: ("on", "i32-exact"),
            bench.I32_ENTRY: ("on", "i32-entry"),
        }.get(self.shared, ("i32",))
        full_write_arms = {
            bench.FULL_WRITE: ("full-write",), bench.I32_BOUNDS: ("on", "i32-bounds"),
            bench.I32_EXACT: ("on", "i32-exact"),
            bench.I32_ENTRY: ("on", "i32-entry"),
        }.get(self.shared, ())

        def succeeded(stdout=b"", stderr=b""):
            return subprocess.CompletedProcess(argv, 0, stdout, stderr)

        if argv[-1] == "-v":
            self.assertEqual(argv, [str(ORIGINAL_ROOT / "build/bender"), "-v"])
            return succeeded(f"{VERSION}\n".encode())
        if argv[0] == OBJDUMP:
            arm = argv[-1]
            self.assertTrue((cwd / arm).is_file())
            helper = ("000000010000032c <_nx_2>:\n10000032c:\tbl\t0x100000334 <_nx_wpo_unboxed_1>\n"
                      "100000330:\tret\n0000000100000334 <_nx_wpo_unboxed_1>:\n"
                      "100000334:\tcmp\tw0, #0\n100000338:\tret\n"
                        if arm.removesuffix("-probe") in write_arms else "")
            return succeeded(f"\n{arm}:\tfile format mach-o arm64\n\nDisassembly of section __TEXT,__text:\n"
                             f"0000000100000328 <_main>:\n100000328:\tret\n{helper}".encode())
        if argv[0].startswith("./"):
            arm, n = argv[0][2:], int(argv[1])
            self.launches.append((n, arm))
            self.assertNotIn(bench.SWITCH, env)
            self.assertNotIn(bench.I32_SWITCH, env)
            self.assertNotIn(bench.SHARED_SWITCH, env)
            self.assertNotIn(bench.REGION_SWITCH, env)
            self.assertNotIn(bench.FULL_WRITE_SWITCH, env)
            self.assertNotIn(bench.I32_BOUNDS_SWITCH, env)
            self.assertNotIn(bench.I32_EXACT_SWITCH, env)
            self.assertNotIn(bench.I32_ENTRY_SWITCH, env)
            stderr = b"native_init: registered 1 wrappers\n" if arm != "c" else b""
            if arm.endswith("-probe"):
                stderr += b"wpo-unboxed boxed=0 strip=0\n"
                mode = arm.removesuffix("-probe")
                if mode in write_arms:
                    hits = math.factorial(n) - int(self.shared and n == 10)
                    stderr += f"wpo-unboxed write={hits}\nwpo-unboxed length={hits}\n".encode()
                    if mode in signed_arms:
                        stderr += f"wpo-unboxed i32={hits}\n".encode()
                    if ((arm == "i32-probe" and self.shared == bench.REGIONS) or
                            (arm == "regions-probe" and self.shared == bench.REGIONS_F64)):
                        stderr += f"wpo-unboxed result={hits} recovered=0\n".encode()
            elif self.i32 or self.shared == bench.REGIONS_F64:
                delays = {"off": 2, "on": 0, "i32": 1, "regions": 1, "full-write": 1,
                          "i32-bounds": 1, "i32-exact": 1, "i32-entry": 1, "c": 0}
                for _ in range(delays[arm]):
                    next(self.ticks)
            return succeeded(GAMES[n], stderr)

        arm = PurePosixPath(argv[argv.index("-o") + 1]).name
        mode = arm.removesuffix("-probe")
        self.assertEqual(bench.PROBE_FLAG in argv, arm.endswith("-probe"))
        active = arm in write_arms
        self.assertEqual(env.get(bench.SWITCH), "1" if active and not self.shared else None)
        self.assertEqual(env.get(bench.SHARED_SWITCH), "1" if active and self.shared else None)
        signed = arm in signed_arms
        self.assertEqual(env.get(bench.I32_SWITCH), "1" if signed else None)
        region = (self.shared == bench.REGIONS and arm == "i32") or (
            self.shared == bench.REGIONS_F64 and arm == "regions")
        self.assertEqual(env.get(bench.REGION_SWITCH), "1" if region else None)
        full_write = arm in full_write_arms
        self.assertEqual(env.get(bench.FULL_WRITE_SWITCH), "1" if full_write else None)
        bounds = self.shared == bench.I32_BOUNDS and arm == "i32-bounds"
        self.assertEqual(env.get(bench.I32_BOUNDS_SWITCH), "1" if bounds else None)
        exact = (self.shared == bench.I32_EXACT and arm == "i32-exact") or (
            self.shared == bench.I32_ENTRY and arm in ("on", "i32-entry"))
        self.assertEqual(env.get(bench.I32_EXACT_SWITCH), "1" if exact else None)
        entry = self.shared == bench.I32_ENTRY and arm == "i32-entry"
        self.assertEqual(env.get(bench.I32_ENTRY_SWITCH), "1" if entry else None)
        if arm.endswith("-probe"):
            self.assertEqual(argv[0], CC)
            self.assertIn(str(ORIGINAL_OUT / f"{mode}.c"), argv)
            self.assertIn(str(ORIGINAL_OUT / f"{mode}-native/native.c"), argv)
        elif arm != "c":
            self.assertEqual(env["BENDER_WPO_UNBOXED"], "0" if mode == "native" else "1")
            self.assertEqual(env["BENDER_WPO_PGO"], "0" if mode == "native" else "1")
            self.assertEqual(env["BENDER_WPO_INCREMENTAL"], "0")
            self.assertIn("--no-auto-pgo", argv)
            self.assertIn("--no-jit", argv)
            for key in bench.PREREQUISITES:
                self.assertEqual(env.get(key), "1" if mode != "native" and not self.shared else None)
            launcher, native = bench.generated_files(arm)
            trace = f"{arm}.compiler-argv"
            self.assertEqual(env["PAIR_COUNT_CC_TRACE"], str(ORIGINAL_OUT / trace))
            args = [CC, *CC_OPTIONS, *AOT_FLAGS, NO_TELEMETRY,
                    '-DBENDER_AOT_SRC_HASH="1"', '-DBENDER_AOT_PATH_TAG="2"',
                    "-I", ORIGINAL_ROOT / "build", "-I", ORIGINAL_ROOT / "src/include",
                    ORIGINAL_OUT / launcher, ORIGINAL_OUT / native, ORIGINAL_ROOT / "build/libbender.a", *METAL,
                    "-lm", "-lpthread", "-o", ORIGINAL_OUT / arm]
            (cwd / trace).write_bytes(("\0".join(map(str, args)) + "\0\0").encode())
            (cwd / native).parent.mkdir()
            (cwd / launcher).write_bytes(b"/* launcher */\n")
            raw = f"/* {mode} */\n".encode()
            if full_write:
                raw += b"NX_WPO_UNBOXED_NOINLINE static int nx_wpo_unboxed_1(void) {\n"
                raw += bench.FULL_WRITE_MARKER + b"\n"
                if bounds:
                    raw += b"  /* WPO i32 induction bounds */\n" * 2
                raw += b"return 1;\n}\n"
            if active:
                raw += b"static BenderNativeStep nx_2(void) {\n"
                if self.shared:
                    raw += bench.SHARED_MARKER + b"\n"
                raw += bench.MARKER + b"\n"
                if signed:
                    raw += bench.I32_MARKER + b"\n"
                if exact:
                    raw += b"  /* WPO exact i32 FP status */\n"
                if region:
                    raw += bench.REGION_MARKER + b"\nNX_RESULT_ENTER();\n"
                if entry:
                    raw += (b"/* WPO nonallocating i32 entry */\n"
                            b"if (nxargc_ == 3 && bender_native_array_write_ok(f, nxcallee_, &d, nxargc_, sp)) {\n")
                raw += b"if (nx_wpo_unboxed_1(x)) {}\n"
                if entry:
                    raw += b"}\n"
                raw += b"NX_BOUNDARY(1);\n}\n"
            (cwd / native).write_bytes(raw)
        (cwd / arm).write_bytes(f"image: {mode if arm == 'off-probe' else arm}".encode())
        return succeeded(b"build log\n")

    def produce(self, i32=False, shared=False):
        self.i32 = i32
        self.shared = shared
        self.ticks = count(step=1_000_000)
        with (patch.object(os, "getloadavg", return_value=(1, 2, 3), create=True),
              patch.dict(os.environ, {**dict.fromkeys(bench.PREREQUISITES, "1"),
                                      "CC": "cc", bench.SWITCH: "1", bench.I32_SWITCH: "1",
                                      bench.SHARED_SWITCH: "1", bench.REGION_SWITCH: "1",
                                      bench.FULL_WRITE_SWITCH: "1", bench.I32_BOUNDS_SWITCH: "1",
                                      bench.I32_EXACT_SWITCH: "1", bench.I32_ENTRY_SWITCH: "1",
                                      "BENDER_NATIVE_LOOP_STRIP": "0", "BENDER_WPO_ARRAY_TRANSFER": "1",
                                      "BENDER_WPO_LOOP_NUMBERS": "1", "CCC_OVERRIDE_OPTIONS": "bad"}),
              patch.object(bench, "command_paths", return_value=(ORIGINAL_ROOT, ORIGINAL_OUT, CC, OBJDUMP)),
              patch.object(bench.platform, "platform", return_value="test platform"),
              patch.object(bench.time, "perf_counter_ns", side_effect=self.ticks),
              patch.object(bench.transfer, "toolchain_hashes", return_value=TOOLCHAIN),
              patch.object(subprocess, "check_output",
                           side_effect=lambda cmd, **kw: b"" if cmd[1] == "status" else REVISION + "\n"),
              patch.object(subprocess, "run", side_effect=self.fake_run)):
            self.report = bench.measure(self.out, i32, shared)

    def rewrite(self, name, raw):
        (self.out / name).write_bytes(raw)
        self.report["files"][name] = bench.sha256(raw)

    def reject(self, message):
        (self.out / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, message):
            bench.verify(self.out, self.i32, self.shared)
        self.assertFalse(self.destination.exists())

    def test_balanced_capture_movable_offline_and_csv_is_exclusive(self):
        self.produce()
        self.assertEqual(self.launches, bench.probe_order() + [launch for block in bench.block_orders()
                                                              for launch in block])
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (self.scratch / "unavailable", digest)
                                          for name, (_, digest) in bench.CANONICAL.items()}),
              redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO())):
            bench.main(["--verify", str(moved), "--csv", str(self.destination)])
            with self.assertRaises(SystemExit) as error:
                bench.main(["--verify", str(moved), "--csv", str(self.destination)])
            self.assertEqual(error.exception.code, 1)
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 64)
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in bench.ARM_LABELS.values()})
        self.assertEqual({(r["n"], r["probe_write_commits"]) for r in rows if r["arm"] == "wpo+write"},
                         {(str(n), str(math.factorial(n))) for n in bench.SIZES})
        self.assertEqual({r["probe_write_commits"] for r in rows if r["arm"] == "wpo"}, {"0"})

    def test_probe_counts_and_stderr_grammar(self):
        for n in bench.SIZES:
            prefix = b"native_init: registered 2 wrappers\nwpo-unboxed boxed=10 strip=20\n"

            def check(arm, suffix):
                return bench.check_output(GAMES[n], prefix + suffix, 0, arm, n, GAMES[n])["write_commits"]

            self.assertEqual(check("off-probe", b""), 0)
            self.assertEqual(check("off-probe", b"wpo-unboxed write=0\n"), 0)
            self.assertEqual(check("on-probe", b"wpo-unboxed write=1\n"), 1)
            for suffix, error in (
                (b"", "outside"),
                (b"wpo-unboxed write=0\n", "outside"),
                (f"wpo-unboxed write={math.factorial(n) + 1}\n".encode(), "outside"),
                (b"wpo-unboxed write=1\nwpo-unboxed write=1\n", "duplicate"),
                (b"wpo-unboxed write=01\n", "malformed"),
                (b"wpo-unboxed write=1", "malformed"),
                (b"wpo-unboxed write=1\r\n", "malformed"),
                (b"native executor registration refused id=1\n", "malformed"),
            ):
                with self.subTest(n=n, suffix=suffix), self.assertRaisesRegex(ValueError, error):
                    check("on-probe", suffix)
            with self.assertRaisesRegex(ValueError, "unexpected write commits"):
                check("off-probe", b"wpo-unboxed write=1\n")

    def test_existing_capture_is_refused(self):
        self.out.mkdir()
        with self.assertRaisesRegex(ValueError, "must be fresh"):
            bench.measure(self.out)

    def test_reject_changed_recorded_capture_path(self):
        self.produce()
        self.report["out"] = r"C:\original capture"
        self.reject("out: expected an absolute macOS path")
        self.report["out"] = "/different capture"
        self.reject("unexpected common settings")

    def test_missing_linked_helper(self):
        self.produce()
        path = self.out / "on.disassembly"
        self.rewrite(path.name, path.read_bytes().replace(b"_unboxed_1", b"_unboxed_2"))
        self.reject("missing linked write helper")

    def test_linked_caller_and_helper(self):
        self.produce()
        path = self.out / "on-probe.disassembly"
        saved = path.read_bytes()
        for old, new, message in [
            (b"bl\t0x100000334", b"bl\t0x100000338", "missing linked write call"),
            (b"<_nx_2>", b"<_nx_3>", "missing linked write caller"),
            (b"cmp\tw0, #0", b"ret", "empty linked write helper"),
        ]:
            self.rewrite(path.name, saved.replace(old, new))
            self.reject(message)

    def test_rehashed_inputs_must_still_be_canonical(self):
        self.produce()
        self.rewrite("fannkuch.ben", b"(print :edited)\n")
        self.reject("noncanonical Fannkuch input")

    def test_rehashed_oracle_must_still_be_canonical(self):
        self.produce()
        self.rewrite("fannkuch.7.expected", b"unverified output\n")
        self.reject("noncanonical Fannkuch input")

    def test_rehashed_timed_stdout_must_match_oracle(self):
        self.produce()
        self.rewrite("block-1-off-7.out", GAMES[10])
        self.reject("canonical stdout mismatch")

    def test_timed_output_cannot_include_probe_telemetry(self):
        self.produce()
        self.rewrite("block-1-on-7.err", b"wpo-unboxed write=1\n")
        self.reject("unexpected timed stderr")

    def test_verifier_rechecks_probe_stdout(self):
        self.produce()
        self.rewrite("check-on-probe-10.out", GAMES[7])
        self.reject("canonical stdout mismatch")

    def test_verifier_rechecks_probe_counter(self):
        self.produce()
        self.rewrite("check-on-probe-7.err", b"wpo-unboxed write=1\n")
        self.reject("write commits disagree")

    def test_marker_is_required_only_in_write_builds(self):
        self.produce()
        for arm, raw in (("native", bench.MARKER), ("off", bench.MARKER), ("on", b"/* absent */\n")):
            with self.subTest(arm=arm):
                _, name = bench.generated_files(arm)
                saved = (self.out / name).read_bytes()
                self.rewrite(name, raw)
                self.reject("unexpected mutable-call emission")
                self.rewrite(name, saved)

    def test_probes_recompile_timed_sources(self):
        self.produce()
        argv = self.report["builds"]["on-probe"]["argv"]
        for name in bench.generated_files("on"):
            with self.subTest(name=name):
                source = str(ORIGINAL_OUT / name)
                i = argv.index(source)
                argv[i] += ".other"
                self.reject("unexpected build command")
                argv[i] = source

    def test_build_receipts_check_prerequisites_and_separate_probes(self):
        self.produce()
        self.report["builds"]["off"]["settings"][bench.PREREQUISITES[0]] = "0"
        self.reject("unexpected build command")
        self.report["builds"]["off"]["settings"][bench.PREREQUISITES[0]] = "1"
        self.report["builds"]["on"]["argv"].extend(("--ldflags", bench.PROBE_FLAG))
        self.reject("unexpected build command")

    def test_disassembly_must_be_retained_and_for_the_named_image(self):
        self.produce()
        path = self.out / "on.disassembly"
        raw = path.read_bytes()
        path.unlink()
        self.reject("missing or linked capture artifact")
        path.write_bytes(raw.replace(b"on:", b"off:"))
        self.reject("SHA-256 mismatch")
        self.rewrite(path.name, path.read_bytes())
        self.reject("missing linked disassembly of main")

    def test_verifier_checks_launch_order_and_summary(self):
        self.produce()
        self.report["blocks"][0].reverse()
        self.reject("wrong launch order or image")
        self.report["blocks"][0].reverse()
        self.report["wins"]["7"] = 9
        self.reject("wins disagrees")

    def test_i32_balanced_capture_and_offline_csv(self):
        self.produce(i32=True)
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "i32")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "i32": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)], {"write_vs_wpo": 8, "i32_vs_wpo": 8, "i32_vs_write": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO())):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved)
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True, shared=True)
            bench.main(["--i32", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in ("wpo", "wpo+write", "wpo+write+i32", "c")})
        self.assertEqual({(r["i32_wins_vs_wpo"], r["i32_wins_vs_write"]) for r in rows
                          if r["arm"] == "wpo+write+i32"}, {("8", "0")})
        for row in rows:
            arm = row["arm"]
            hits = str(math.factorial(int(row["n"])))
            self.assertEqual(row["i32_sites"], "1" if arm == "wpo+write+i32" else "0")
            self.assertEqual(row["probe_i32_commits"], {"wpo": "0", "wpo+write": "0",
                                                      "wpo+write+i32": hits, "c": ""}[arm])

    def test_i32_counter_is_required_exactly_on_positive_probe(self):
        self.produce(i32=True)
        target = "check-i32-probe-7.err"
        positive = b"wpo-unboxed write=5040\nwpo-unboxed length=5040\n"
        for suffix, error in (
            (b"", "i32 commits must equal write commits"),
            (b"wpo-unboxed i32=5039\n", "i32 commits must equal write commits"),
            (b"wpo-unboxed i32=0\n", "i32 commits must equal write commits"),
            (b"wpo-unboxed i32=05040\n", "malformed probe stderr"),
            (b"wpo-unboxed i32=5040\n" * 2, "duplicate i32 probe row"),
        ):
            with self.subTest(suffix=suffix):
                self.rewrite(target, positive + suffix)
                self.reject(error)
        for length in (b"", b"wpo-unboxed length=5039\n"):
            with self.subTest(length=length):
                self.rewrite(target, b"wpo-unboxed write=5040\n" + length + b"wpo-unboxed i32=5040\n")
                self.reject("length hits below write commits")
        self.rewrite(target, positive + b"wpo-unboxed i32=5040\n")
        for arm in ("off", "on"):
            with self.subTest(arm=arm):
                name = f"check-{arm}-probe-7.err"
                saved = (self.out / name).read_bytes()
                self.rewrite(name, saved + b"wpo-unboxed i32=0\n")
                self.reject("unexpected i32 probe row")
                self.rewrite(name, saved)
        self.rewrite("block-1-i32-7.err", b"wpo-unboxed i32=5040\n")
        self.reject("unexpected timed stderr")

    def test_result_region_signed_control_and_recovery_evidence(self):
        self.produce(i32=True, shared=bench.REGIONS)
        with redirect_stdout(io.StringIO()):
            bench.main(["--regions", "--verify", str(self.out), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 64)
        self.assertEqual({r["arm"] for r in rows}, {"wpo", "wpo+shared+i32", "wpo+shared+i32+regions", "c"})
        self.assertEqual({r["result_entries"] for r in rows if r["arm"].endswith("+regions")}, {"5040", "3628799"})
        self.assertEqual(self.report["wins"]["10"]["regions_vs_signed"], 0)
        self.destination.unlink()
        name = "check-i32-probe-7.err"
        raw = (self.out / name).read_bytes()
        for bad in (raw.replace(b"result=5040", b"result=5039"), raw.replace(b"recovered=0", b"recovered=5041")):
            self.rewrite(name, bad)
            self.reject("entries must match")
        self.rewrite(name, raw)
        self.report["loads"].pop()
        self.reject("invalid one-minute loads")

    def test_binary64_regions_balance_verify_offline_and_export_csv(self):
        self.produce(shared=bench.REGIONS_F64)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-result-regions-f64-v1")
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "regions")])
        self.assertEqual(self.report["i32_sites"],
                         dict.fromkeys(("off", "on", "regions", "off-probe", "on-probe", "regions-probe"), 0))
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "regions": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)], {"f64_vs_wpo": 8, "regions_vs_wpo": 8, "regions_vs_f64": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (self.scratch / "unavailable", digest)
                                          for name, (_, digest) in bench.CANONICAL.items()}),
              redirect_stdout(io.StringIO()) as stdout):
            with self.assertRaisesRegex(ValueError, "wrong mutable-call capture schema"):
                bench.verify(moved, i32=True, shared=bench.REGIONS)
            bench.main(["--regions-f64", "--verify", str(moved), "--csv", str(self.destination)])
        self.assertEqual(json.loads(stdout.getvalue())["result_entries"], self.report["result_entries"])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        labels = ("wpo", "wpo+shared+f64", "wpo+shared+f64+regions", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["probe_write_commits"], dict(zip(labels, ("0", hits, hits, "")))[arm])
            self.assertEqual(row["i32_sites"], "0")
            self.assertEqual(row["probe_i32_commits"], "" if arm == "c" else "0")
            self.assertEqual(row["result_entries"], dict(zip(labels, ("0", "0", hits, "")))[arm])
            self.assertEqual(row["result_recoveries"], "" if arm == "c" else "0")
            self.assertEqual(row["regions_wins_vs_f64"], "0" if arm == labels[2] else "")

    def test_binary64_regions_reject_signed_settings_markers_and_hits(self):
        self.produce(shared=bench.REGIONS_F64)
        for arm in ("off", "on", "regions"):
            with self.subTest(arm=arm):
                settings = self.report["builds"][arm]["settings"]
                settings[bench.I32_SWITCH] = "1"
                self.reject("unexpected build command")
                del settings[bench.I32_SWITCH]
                _, native = bench.generated_files(arm)
                raw = (self.out / native).read_bytes()
                self.rewrite(native, raw + bench.I32_MARKER)
                self.reject("expected checked i32 markers")
                self.rewrite(native, raw)
                name = f"check-{arm}-probe-7.err"
                raw = (self.out / name).read_bytes()
                for hits in (0, 5040):
                    self.rewrite(name, raw + f"wpo-unboxed i32={hits}\n".encode())
                    self.reject("unexpected i32 probe row")
                self.rewrite(name, raw)
        self.report["probe_i32_hits"]["regions-probe"]["7"] = 1
        self.reject("probe_i32_hits disagrees")

    def test_binary64_regions_require_executed_region_at_linked_write_site(self):
        self.produce(shared=bench.REGIONS_F64)
        for name, old, replacement, error in (
            ("regions-native/native.c", bench.REGION_MARKER, b"", "missing binary64 result region"),
            ("regions-native/native.c", b"NX_RESULT_ENTER();", b"", "missing binary64 result region"),
            ("regions-probe.disassembly", b"bl\t0x100000334", b"bl\t0x100000338", "missing linked write call"),
            ("check-regions-probe-7.err", b"result=5040 recovered=0\n", b"result=5039 recovered=0\n",
             "result region entries must match write commits"),
            ("check-regions-probe-7.err", b"recovered=0\n", b"recovered=5041\n",
             "result region entries must match write commits"),
            ("check-on-probe-7.err", b"write=5040\n", b"write=5040\nwpo-unboxed result=5040 recovered=0\n",
             "malformed probe stderr"),
        ):
            with self.subTest(name=name, old=old):
                raw = (self.out / name).read_bytes()
                self.assertIn(old, raw)
                self.rewrite(name, raw.replace(old, replacement))
                self.reject(error)
                self.rewrite(name, raw)
        self.rewrite("block-1-regions-7.out", GAMES[10])
        self.reject("canonical stdout mismatch")

    def test_binary64_regions_require_equal_write_commits(self):
        self.produce(shared=bench.REGIONS_F64)
        name = "check-on-probe-7.err"
        self.rewrite(name, (self.out / name).read_bytes().replace(b"5040", b"5039"))
        control = next(run for run in self.report["probes"] if (run["n"], run["arm"]) == (7, "on-probe"))
        control.update(write_commits=5039, length_hits=5039)
        self.reject("shared arms must commit the same writes")

    def test_binary64_regions_flags_exclude_signed_modes(self):
        for flag in ("--i32", "--regions"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--regions-f64", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)

    def test_full_write_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=bench.FULL_WRITE)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-full-write-v1")
        self.assertEqual(self.report["full_write_sites"],
                         {"off": 0, "on": 0, "full-write": 1, "off-probe": 0, "on-probe": 0, "full-write-probe": 1})
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "full-write")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "full-write": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)],
                             {"signed_vs_wpo": 8, "full_write_vs_wpo": 8, "full_write_vs_signed": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              redirect_stdout(io.StringIO())):
            bench.main(["--full-write", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        labels = ("wpo", "wpo+shared+i32", "wpo+shared+i32+full-write", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["probe_i32_commits"], dict(zip(labels, ("0", hits, hits, "")))[arm])
            self.assertEqual(row["full_write_sites"], "1" if arm == labels[2] else "0")
            self.assertEqual((row["load_before_1m"], row["load_after_1m"]), ("1", "1"))
            self.assertEqual(row["full_write_wins_vs_signed"], "0" if arm == labels[2] else "")
            self.assertNotIn("result_entries", row)

    def test_full_write_marker_is_unique_to_experimental_arm(self):
        self.produce(i32=True, shared=bench.FULL_WRITE)
        for arm in ("off", "on", "full-write"):
            _, name = bench.generated_files(arm)
            raw = (self.out / name).read_bytes()
            for marker, error in (
                (b"/* WPO i32 full overwrite */", "i32 full overwrite marker count"),
                (bench.I32_BOUNDS_MARKER, "i32 induction bounds marker count"),
                (bench.I32_EXACT_MARKER, "exact i32 FP status marker count"),
                (bench.REGION_MARKER, "unexpected result region"),
            ):
                with self.subTest(arm=arm, marker=marker):
                    self.rewrite(name, raw + marker)
                    self.reject(error)
                    self.rewrite(name, raw)
        _, name = bench.generated_files("full-write")
        raw = (self.out / name).read_bytes()
        self.rewrite(name, raw.replace(bench.FULL_WRITE_MARKER, b""))
        self.reject("i32 full overwrite marker count must be 1, found 0")
        self.rewrite(name, raw)
        self.report["full_write_sites"]["full-write-probe"] = 0
        self.reject("full_write_sites: generated site count disagrees")

    def test_full_write_receipts_require_only_the_experimental_switch(self):
        self.produce(i32=True, shared=bench.FULL_WRITE)
        builds = self.report["builds"]
        candidate = builds["full-write"]["settings"]
        control = builds["on"]["settings"]
        self.assertEqual(
            {key: value for key, value in candidate.items()
             if key not in ("PAIR_COUNT_CC_TRACE", bench.FULL_WRITE_SWITCH)},
            {key: value for key, value in control.items() if key != "PAIR_COUNT_CC_TRACE"},
        )
        del candidate[bench.FULL_WRITE_SWITCH]
        self.reject("unexpected build command")
        candidate[bench.FULL_WRITE_SWITCH] = "1"
        for arm, switch in (("off", bench.FULL_WRITE_SWITCH), ("on", bench.FULL_WRITE_SWITCH),
                            ("full-write-probe", bench.FULL_WRITE_SWITCH), ("full-write", bench.REGION_SWITCH)):
            with self.subTest(arm=arm, switch=switch):
                settings = builds[arm]["settings"]
                settings[switch] = "1"
                self.reject("unexpected build command")
                del settings[switch]

    def test_full_write_and_signed_control_require_matching_signed_commits(self):
        self.produce(i32=True, shared=bench.FULL_WRITE)
        for arm in ("on", "full-write"):
            with self.subTest(arm=arm):
                name = f"check-{arm}-probe-7.err"
                raw = (self.out / name).read_bytes()
                self.rewrite(name, raw.replace(b"wpo-unboxed i32=5040\n", b""))
                self.reject("i32 commits must equal write commits")
                self.rewrite(name, raw + b"wpo-unboxed result=5040 recovered=0\n")
                self.reject("malformed probe stderr")
                self.rewrite(name, raw)
        name = "check-full-write-probe-7.err"
        self.rewrite(name, (self.out / name).read_bytes().replace(b"5040", b"5039"))
        candidate = next(run for run in self.report["probes"] if (run["arm"], run["n"]) == ("full-write-probe", 7))
        candidate.update(write_commits=5039, length_hits=5039, i32_commits=5039)
        self.reject("shared arms must commit the same writes")

    def test_full_write_excludes_result_region_flags(self):
        for flag in ("--regions", "--regions-f64"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--full-write", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)

    def test_i32_bounds_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=bench.I32_BOUNDS)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-i32-bounds-v1")
        self.assertEqual(self.report["full_write_sites"],
                         {"off": 0, "on": 1, "i32-bounds": 1, "off-probe": 0, "on-probe": 1, "i32-bounds-probe": 1})
        self.assertEqual(self.report["i32_bounds_sites"],
                         {"off": 0, "on": 0, "i32-bounds": 2, "off-probe": 0, "on-probe": 0, "i32-bounds-probe": 2})
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "i32-bounds")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "i32-bounds": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)],
                             {"full_write_vs_wpo": 8, "i32_bounds_vs_wpo": 8, "i32_bounds_vs_full_write": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              redirect_stdout(io.StringIO())):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True, shared=bench.FULL_WRITE)
            bench.main(["--i32-bounds", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        labels = ("wpo", "wpo+shared+i32+full-write", "wpo+shared+i32+full-write+bounds", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["probe_i32_commits"], dict(zip(labels, ("0", hits, hits, "")))[arm])
            self.assertEqual(row["full_write_sites"], "1" if arm in labels[1:3] else "0")
            self.assertEqual(row["i32_bounds_sites"], "2" if arm == labels[2] else "0")
            self.assertEqual((row["load_before_1m"], row["load_after_1m"]), ("1", "1"))
            self.assertEqual(row["full_write_wins_vs_wpo"], "8" if arm == labels[1] else "")
            self.assertEqual(row["i32_bounds_wins_vs_full_write"], "0" if arm == labels[2] else "")

    def test_i32_bounds_requires_markers_in_the_selected_arms(self):
        self.produce(i32=True, shared=bench.I32_BOUNDS)
        for arm, marker, error in (
            ("off", bench.I32_BOUNDS_MARKER, "i32 induction bounds marker count"),
            ("on", bench.I32_BOUNDS_MARKER, "i32 induction bounds marker count"),
            ("i32-bounds", bench.I32_BOUNDS_MARKER, "i32 induction bounds marker count"),
            ("on", bench.FULL_WRITE_MARKER, "i32 full overwrite marker count"),
            ("i32-bounds", bench.FULL_WRITE_MARKER, "i32 full overwrite marker count"),
        ):
            with self.subTest(arm=arm, marker=marker):
                _, name = bench.generated_files(arm)
                raw = (self.out / name).read_bytes()
                self.rewrite(name, raw.replace(marker, b"") if marker in raw else raw + marker)
                self.reject(error)
                self.rewrite(name, raw)
        self.report["i32_bounds_sites"]["i32-bounds-probe"] = 1
        self.reject("i32_bounds_sites: generated site count disagrees")

    def test_i32_bounds_receipts_require_only_the_bounds_switch_difference(self):
        self.produce(i32=True, shared=bench.I32_BOUNDS)
        builds = self.report["builds"]
        candidate = builds["i32-bounds"]["settings"]
        control = builds["on"]["settings"]
        self.assertEqual(candidate["BENDER_WPO_I32_BOUNDS"], "1")
        self.assertEqual(
            {key: value for key, value in candidate.items()
             if key not in ("PAIR_COUNT_CC_TRACE", bench.I32_BOUNDS_SWITCH)},
            {key: value for key, value in control.items() if key != "PAIR_COUNT_CC_TRACE"})
        del candidate[bench.I32_BOUNDS_SWITCH]
        self.reject("unexpected build command")
        candidate[bench.I32_BOUNDS_SWITCH] = "1"
        for arm in ("off", "on", "i32-bounds-probe", "c"):
            with self.subTest(arm=arm):
                settings = builds[arm]["settings"]
                settings[bench.I32_BOUNDS_SWITCH] = "1"
                self.reject("unexpected build command")
                del settings[bench.I32_BOUNDS_SWITCH]

    def test_i32_bounds_excludes_other_comparison_flags(self):
        for flag in ("--full-write", "--regions", "--regions-f64"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--i32-bounds", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)

    def test_i32_exact_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=bench.I32_EXACT)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-i32-exact-v1")
        self.assertEqual(self.report["i32_exact_sites"],
                         {"off": 0, "on": 0, "i32-exact": 1, "off-probe": 0, "on-probe": 0, "i32-exact-probe": 1})
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "i32-exact")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "i32-exact": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)],
                             {"full_write_vs_wpo": 8, "i32_exact_vs_wpo": 8, "i32_exact_vs_full_write": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              redirect_stdout(io.StringIO())):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True, shared=bench.I32_BOUNDS)
            bench.main(["--i32-exact", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        labels = ("wpo", "wpo+shared+i32+full-write", "wpo+shared+i32+full-write+exact", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["probe_i32_commits"], dict(zip(labels, ("0", hits, hits, "")))[arm])
            self.assertEqual(row["full_write_sites"], "1" if arm in labels[1:3] else "0")
            self.assertEqual(row["i32_exact_sites"], "1" if arm == labels[2] else "0")
            self.assertEqual(row["i32_exact_wins_vs_full_write"], "0" if arm == labels[2] else "")
            self.assertNotIn("i32_bounds_sites", row)

    def test_i32_exact_requires_one_marker_at_the_checked_write_call(self):
        self.produce(i32=True, shared=bench.I32_EXACT)
        marker = bench.I32_EXACT_MARKER
        for arm in ("off", "on", "i32-exact"):
            _, name = bench.generated_files(arm)
            raw = (self.out / name).read_bytes()
            with self.subTest(arm=arm):
                self.rewrite(name, raw + marker)
                self.reject("exact i32 FP status marker count")
                self.rewrite(name, raw + bench.I32_BOUNDS_MARKER)
                self.reject("i32 induction bounds marker count")
                self.rewrite(name, raw)
        _, name = bench.generated_files("i32-exact")
        raw = (self.out / name).read_bytes()
        missing = raw.replace(marker, b"")
        self.rewrite(name, missing)
        self.reject("exact i32 FP status marker count must be 1, found 0")
        self.rewrite(name, missing.replace(b"return 1;", marker + b"\nreturn 1;"))
        self.reject("exact i32 FP status marker at the checked write call")
        self.rewrite(name, raw)
        self.report["i32_exact_sites"]["i32-exact-probe"] = 0
        self.reject("i32_exact_sites: generated site count disagrees")

    def test_i32_exact_receipts_require_only_the_exact_switch_difference(self):
        self.produce(i32=True, shared=bench.I32_EXACT)
        builds = self.report["builds"]
        candidate = builds["i32-exact"]["settings"]
        control = builds["on"]["settings"]
        self.assertEqual(candidate["BENDER_WPO_I32_EXACT"], "1")
        self.assertEqual(
            {key: value for key, value in candidate.items()
             if key not in ("PAIR_COUNT_CC_TRACE", bench.I32_EXACT_SWITCH)},
            {key: value for key, value in control.items() if key != "PAIR_COUNT_CC_TRACE"})
        del candidate[bench.I32_EXACT_SWITCH]
        self.reject("unexpected build command")
        candidate[bench.I32_EXACT_SWITCH] = "1"
        for arm, switch in (("off", bench.I32_EXACT_SWITCH), ("on", bench.I32_EXACT_SWITCH),
                            ("i32-exact-probe", bench.I32_EXACT_SWITCH), ("c", bench.I32_EXACT_SWITCH),
                            ("on", bench.I32_BOUNDS_SWITCH), ("i32-exact", bench.I32_BOUNDS_SWITCH)):
            with self.subTest(arm=arm, switch=switch):
                settings = builds[arm]["settings"]
                settings[switch] = "1"
                self.reject("unexpected build command")
                del settings[switch]

    def test_i32_exact_and_full_write_require_matching_signed_commits(self):
        self.produce(i32=True, shared=bench.I32_EXACT)
        name = "check-i32-exact-probe-7.err"
        raw = (self.out / name).read_bytes()
        self.rewrite(name, raw.replace(b"i32=5040", b"i32=5039"))
        self.reject("i32 commits must equal write commits")
        self.rewrite(name, raw.replace(b"5040", b"5039"))
        run = next(run for run in self.report["probes"] if (run["arm"], run["n"]) == ("i32-exact-probe", 7))
        run.update(write_commits=5039, length_hits=5039, i32_commits=5039)
        self.reject("shared arms must commit the same writes")

    def test_i32_exact_excludes_other_comparison_flags(self):
        for flag in ("--full-write", "--i32-bounds", "--regions", "--regions-f64"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--i32-exact", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)

    def test_i32_receipts_and_summary_must_match_retained_evidence(self):
        self.produce(i32=True)
        run = next(run for run in self.report["probes"] if run["arm"] == "i32-probe" and run["n"] == 7)
        run["i32_commits"] -= 1
        self.reject("i32 commits disagree")
        run["i32_commits"] += 1
        self.report["probe_i32_hits"]["i32-probe"]["7"] -= 1
        self.reject("probe_i32_hits disagrees")
        self.report["probe_i32_hits"]["i32-probe"]["7"] += 1
        self.report["wins"]["7"]["i32_vs_write"] += 1
        self.reject("wins disagrees")

    def test_i32_markers_belong_to_checked_write_calls(self):
        self.produce(i32=True)
        for arm, marker in (("off", bench.I32_MARKER), ("on", bench.I32_MARKER), ("i32", b"")):
            with self.subTest(arm=arm):
                _, name = bench.generated_files(arm)
                saved = (self.out / name).read_bytes()
                self.rewrite(name, saved.replace(bench.I32_MARKER, b"") + marker)
                self.reject("expected checked i32 markers")
                self.rewrite(name, saved)
        _, name = bench.generated_files("i32")
        saved = (self.out / name).read_bytes()
        self.rewrite(name, saved.replace(bench.I32_MARKER, b"") + bench.I32_MARKER)
        self.reject("expected checked i32 markers")

    def test_i32_build_replays_stock_compiler_and_only_adds_i32_switch(self):
        self.produce(i32=True)
        builds = self.report["builds"]
        settings = builds["i32"]["settings"]
        self.assertEqual(
            {key: value for key, value in settings.items() if key not in ("PAIR_COUNT_CC_TRACE", bench.I32_SWITCH)},
            {key: value for key, value in builds["on"]["settings"].items() if key != "PAIR_COUNT_CC_TRACE"})
        settings[bench.I32_SWITCH] = "0"
        self.reject("unexpected build command")
        settings[bench.I32_SWITCH] = "1"
        name = "i32.compiler-argv"
        raw = (self.out / name).read_bytes()
        self.rewrite(name, raw.replace(b"-o\0", b"-ffast-math\0-o\0"))
        self.reject("unexpected AOT compile or link arguments")
        self.rewrite(name, raw)
        for arm in ("off", "on", "i32"):
            argv = builds[f"{arm}-probe"]["argv"]
            for name in bench.generated_files(arm):
                with self.subTest(arm=arm, name=name):
                    source = str(ORIGINAL_OUT / name)
                    index = argv.index(source)
                    argv[index] += ".other"
                    self.reject("unexpected build command")
                    argv[index] = source

    def test_i32_probe_has_its_own_image_receipt(self):
        self.produce(i32=True)
        name = "i32-probe"
        saved = (self.out / name).read_bytes()
        for arm in ("i32", "off-probe", "on-probe"):
            with self.subTest(arm=arm):
                self.rewrite(name, (self.out / arm).read_bytes())
                self.reject("expected distinct write-enabled timed and probe images")
        self.rewrite(name, saved)
        positive = next(run for run in self.report["probes"] if run["arm"] == name)
        positive["binary"] = self.report["files"]["i32"]
        self.reject("wrong launch order or image")

    def test_shared_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=True)
        self.assertEqual(self.report["schema"], bench.SHARED_SCHEMA)
        self.assertEqual(self.report["shared_sites"],
                         {"off": 0, "off-probe": 0, "on": 1, "on-probe": 1, "i32": 1, "i32-probe": 1})
        for n in bench.SIZES:
            self.assertEqual(self.report["wins"][str(n)], {"shared_vs_wpo": 8, "i32_vs_wpo": 8, "i32_vs_shared": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (self.scratch / "unavailable", digest)
                                          for name, (_, digest) in bench.CANONICAL.items()}),
              redirect_stdout(io.StringIO())):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True)
            bench.main(["--i32", "--shared", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in ("wpo", "wpo+shared", "wpo+shared+i32", "c")})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["shared_sites"], "1" if arm.startswith("wpo+shared") else "0")
            self.assertEqual(row["probe_write_commits"],
                             {"wpo": "0", "wpo+shared": hits, "wpo+shared+i32": hits, "c": ""}[arm])
            self.assertEqual(row["probe_i32_commits"],
                             {"wpo": "0", "wpo+shared": "0", "wpo+shared+i32": hits, "c": ""}[arm])
        self.assertEqual({r["shared_wins_vs_wpo"] for r in rows if r["arm"] == "wpo+shared"}, {"8"})
        self.assertEqual({r["i32_wins_vs_shared"] for r in rows if r["arm"] == "wpo+shared+i32"}, {"0"})

    def test_shared_requires_cli_i32(self):
        with redirect_stderr(io.StringIO()) as stderr, self.assertRaises(SystemExit) as error:
            bench.main(["--shared", "--verify", str(self.out)])
        self.assertEqual(error.exception.code, 2)
        self.assertIn("--shared requires --i32", stderr.getvalue())

    def test_shared_build_receipts_require_only_the_shared_and_signed_switches(self):
        self.produce(i32=True, shared=True)
        builds = self.report["builds"]
        for arm, switch in (("on", bench.SHARED_SWITCH), ("i32", bench.I32_SWITCH)):
            settings = builds[arm]["settings"]
            del settings[switch]
            self.reject("unexpected build command")
            settings[switch] = "1"
        for arm in ("off", "on", "i32"):
            for switch in (*bench.PREREQUISITES, bench.SWITCH):
                settings = builds[arm]["settings"]
                settings[switch] = "1"
                self.reject("unexpected build command")
                del settings[switch]
        self.report["schema"] = bench.I32_SCHEMA
        self.reject("wrong mutable-call capture schema")

    def test_shared_markers_must_be_on_the_write_sites(self):
        self.produce(i32=True, shared=True)
        _, name = bench.generated_files("off")
        off = (self.out / name).read_bytes()
        self.rewrite(name, off + bench.SHARED_MARKER)
        self.reject("expected shared storage markers")
        self.rewrite(name, off)
        for arm in ("on", "i32"):
            _, name = bench.generated_files(arm)
            raw = (self.out / name).read_bytes()
            without_marker = raw.replace(bench.SHARED_MARKER, b"")
            for altered, error in (
                (without_marker, "expected shared storage markers"),
                (without_marker + bench.SHARED_MARKER, "expected shared storage markers"),
                (raw.replace(bench.SHARED_MARKER, bench.GUARDED_LENGTH_MARKER), "unexpected guarded length marker"),
            ):
                with self.subTest(arm=arm, altered=altered):
                    self.rewrite(name, altered)
                    self.reject(error)
            self.rewrite(name, raw)
        self.report["shared_sites"]["i32-probe"] = 0
        self.reject("shared_sites: generated site count disagrees")

    def test_shared_probes_require_matching_writes_and_exact_signed_commits(self):
        self.produce(i32=True, shared=True)
        signed = "check-i32-probe-7.err"
        writes = b"wpo-unboxed write=5040\n"
        length = b"wpo-unboxed length=5040\n"
        i32 = b"wpo-unboxed i32=5040\n"
        self.rewrite(signed, writes + length + b"wpo-unboxed i32=5039\n")
        self.reject("i32 commits must equal write commits")
        self.rewrite(signed, writes + i32)
        self.reject("shared helper hits must equal write commits")
        self.rewrite(signed, writes + length + i32)

        self.rewrite("check-on-probe-7.err", b"wpo-unboxed write=5039\nwpo-unboxed length=5039\n")
        run = next(run for run in self.report["probes"] if (run["n"], run["arm"]) == (7, "on-probe"))
        run.update(write_commits=5039, length_hits=5039)
        self.report["probe_hits"]["on-probe"]["7"] = 5039
        self.report["probe_length_hits"]["on-probe"]["7"] = 5039
        self.reject("shared arms must commit the same writes")


if __name__ == "__main__":
    unittest.main()
