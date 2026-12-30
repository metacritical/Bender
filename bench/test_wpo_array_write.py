"""AI-authored offline tests for the canonical Fannkuch array-write capture."""

from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
import csv
import io
from itertools import count
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import wpo_array_write as bench
from wpo_pair_count import AOT_FLAGS, CC_OPTIONS, METAL, NO_TELEMETRY


REVISION = "5d7cd0528f958d6166bdda9fb0a8801eef0fd1c6"
VERSION = "2.0.0-5d7cd0528"
TOOLCHAIN = {name: "a" * 64 for name in bench.transfer.TOOLCHAIN}
GAMES = {n: bench.CANONICAL[f"fannkuch.{n}.expected"][0].read_bytes() for n in bench.SIZES}


class EvidenceTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.scratch = Path(temp.name).resolve()
        self.out = self.scratch / "capture"
        self.destination = self.scratch / "verified.csv"
        self.launches = []

    def fake_run(self, argv, *, cwd, env, stdin, capture_output, timeout):
        self.assertEqual(cwd, self.out)
        self.assertEqual(stdin, subprocess.DEVNULL)
        self.assertTrue(capture_output)
        self.assertEqual(env["XDG_CACHE_HOME"], str(self.out / "cache"))
        self.assertEqual(env["BENDER_NO_PROFILE"], "1")
        self.assertEqual(env["BENDER_NUM_THREADS"], "1")
        self.assertNotIn("BENDER_NATIVE_LOOP_STRIP", env)
        self.assertNotIn("BENDER_WPO_ARRAY_TRANSFER", env)
        self.assertNotIn("CCC_OVERRIDE_OPTIONS", env)

        def succeeded(stdout=b"", stderr=b""):
            return subprocess.CompletedProcess(argv, 0, stdout, stderr)

        if argv[-1] == "-v":
            return succeeded(f"{VERSION}\n".encode())
        if argv[0] == "/usr/bin/objdump":
            arm = argv[-1]
            self.assertTrue((cwd / arm).is_file())
            helper = ("000000010000032c <_nx_wpo_unboxed_1>:\n10000032c:\tret\n"
                      if arm in ("on", "on-probe") else "")
            return succeeded(f"\n{arm}:\tfile format mach-o arm64\n\nDisassembly of section __TEXT,__text:\n"
                             f"0000000100000328 <_main>:\n100000328:\tret\n{helper}".encode())
        if argv[0].startswith("./"):
            arm, n = argv[0][2:], int(argv[1])
            self.launches.append((n, arm))
            self.assertNotIn(bench.SWITCH, env)
            stderr = b"native_init: registered 1 wrappers\n" if arm != "c" else b""
            if arm in bench.PROBES:
                stderr += b"wpo-unboxed boxed=0 strip=0\n"
            if arm == "on-probe":
                stderr += f"wpo-unboxed write={math.factorial(n)}\n".encode()
            return succeeded(GAMES[n], stderr)

        arm = Path(argv[argv.index("-o") + 1]).name
        mode = arm.removesuffix("-probe")
        self.assertEqual(bench.PROBE_FLAG in argv, arm in bench.PROBES)
        self.assertEqual(env.get(bench.SWITCH), "1" if arm == "on" else None)
        if arm in bench.PROBES:
            self.assertIn(str(cwd / f"{mode}.c"), argv)
            self.assertIn(str(cwd / f"{mode}-native/native.c"), argv)
        elif arm != "c":
            self.assertEqual(env["BENDER_WPO_UNBOXED"], "0" if mode == "native" else "1")
            self.assertEqual(env["BENDER_WPO_PGO"], "0" if mode == "native" else "1")
            self.assertEqual(env["BENDER_WPO_INCREMENTAL"], "0")
            self.assertIn("--no-auto-pgo", argv)
            self.assertIn("--no-jit", argv)
            for key in bench.PREREQUISITES:
                self.assertEqual(env.get(key), "1" if mode != "native" else None)
            launcher, native = (cwd / name for name in bench.generated_files(arm))
            args = ["/usr/bin/cc", *CC_OPTIONS, *AOT_FLAGS, NO_TELEMETRY,
                    '-DBENDER_AOT_SRC_HASH="1"', '-DBENDER_AOT_PATH_TAG="2"',
                    "-I", bench.ROOT / "build", "-I", bench.ROOT / "src/include",
                    launcher, native, bench.ROOT / "build/libbender.a", *METAL,
                    "-lm", "-lpthread", "-o", cwd / arm]
            Path(env["PAIR_COUNT_CC_TRACE"]).write_bytes(("\0".join(map(str, args)) + "\0\0").encode())
            native.parent.mkdir()
            launcher.write_bytes(b"/* launcher */\n")
            native.write_bytes(bench.MARKER + b"\nif (nx_wpo_unboxed_1(x)) {}\n"
                               if mode == "on" else f"/* {mode} */\n".encode())
        (cwd / arm).write_bytes(f"image: {mode if arm == 'off-probe' else arm}".encode())
        return succeeded(b"build log\n")

    def produce(self):
        ticks = count(step=1_000_000)
        with (patch.dict(os.environ, {"CC": "cc", bench.SWITCH: "1", "BENDER_NATIVE_LOOP_STRIP": "0",
                                     "BENDER_WPO_ARRAY_TRANSFER": "1", "CCC_OVERRIDE_OPTIONS": "bad"}),
              patch.object(bench.shutil, "which", side_effect=lambda name: f"/usr/bin/{name}"),
              patch.object(bench.platform, "platform", return_value="test platform"),
              patch.object(bench.time, "perf_counter_ns", side_effect=ticks),
              patch.object(bench.transfer, "toolchain_hashes", return_value=TOOLCHAIN),
              patch.object(subprocess, "check_output",
                           side_effect=lambda cmd, **kw: b"" if cmd[1] == "status" else REVISION + "\n"),
              patch.object(subprocess, "run", side_effect=self.fake_run)):
            self.report = bench.measure(self.out)

    def rewrite(self, name, raw):
        (self.out / name).write_bytes(raw)
        self.report["files"][name] = bench.sha256(raw)

    def reject(self, message):
        (self.out / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, message):
            bench.verify(self.out)
        self.assertFalse(self.destination.exists())

    def test_balanced_capture_movable_offline_and_csv_is_exclusive(self):
        self.produce()
        self.assertEqual(self.launches, bench.probe_order() + [launch for block in bench.block_orders()
                                                              for launch in block])
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (Path("/unavailable"), digest)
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
                return bench.check_output(GAMES[n], prefix + suffix, 0, arm, n, GAMES[n])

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

    def test_missing_linked_helper(self):
        self.produce()
        path = self.out / "on.disassembly"
        self.rewrite(path.name, path.read_bytes().replace(b"_unboxed_1", b"_unboxed_2"))
        self.reject("missing linked write helper")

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
                i = argv.index(str(self.out / name))
                argv[i] += ".other"
                self.reject("unexpected build command")
                argv[i] = str(self.out / name)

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


if __name__ == "__main__":
    unittest.main()
