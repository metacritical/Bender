"""AI-authored offline fixtures for the paired N-body alias guard qualification."""

import contextlib
import copy
import hashlib
import io
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import wpo_storage
from wpo_spec_report import export


ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "bench/benchmarksgame"
REVISION = "5dc736a4a453017e7524bc9b66d5dc06d1e30e1d"
COMPILER = f"1.0.0-dev-{REVISION[:9]}"
MAKE = ["make", "NATIVE_EXECUTORS=1"]
BUILD_COMMANDS = [MAKE + ["clean"], MAKE + ["-j6", "all"], MAKE + ["test-wpo-array-reuse"],
                  MAKE + ["bench-wpo-storage", 'ARGS=--out "$$SPEC_RESULTS/storage" --array-reuse-entry']]
TIME_ARMS = ("wpo", "off", "on", "c")
SIZES = (1000, 5000000)
ENTRY_GUARD = (b"/* array reuse entry guard */\n"
               b"if (!(bender_checktype(s[0], BENDER_ARRAY) && nxls_array_ranges_disjoint_(a, an, b, bn))) NXLS_BYTES();\n")
READ = b"/* array read reuse */\n%snxls_rv_ = bender_unwrap_number(nxls_areuse_value27_);\n"
CODES = {
    "wpo": b"/* no reuse */\n",
    "off": (b"const int nxls_areuse_ok27_ = bender_checktype(s[0], BENDER_ARRAY) && "
            b"nxls_array_ranges_disjoint_(a, an, b, bn);\n") + READ % b"if (nxls_areuse_ok27_) ",
    "on": ENTRY_GUARD + READ % b"",
}


def sha256(content):
    return hashlib.sha256(content).hexdigest()


class ArrayReuseEntryReportTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.work = self.root / "storage/nbody"
        self.work.parent.mkdir()
        hashes = {name: sha256(name.encode()) for name in ("bender", "libbender.a", "bender.h")}
        self.build = dict(revision=REVISION, compiler=COMPILER, sha256=hashes, commands=BUILD_COMMANDS)
        self.output = {str(n): p.read_bytes() for n, p in zip(
            SIZES, [GAME / "expected/nbody.1000.out", GAME / "expected/perf/nbody.5000000.out"])}
        self.invocations = []
        with (patch.object(wpo_storage.subprocess, "run", self.process),
              patch.object(wpo_storage.time, "perf_counter_ns", return_value=0),
              patch.dict(os.environ, {"BENDER_WPO_ARRAY_REUSE": "bad", "BENDER_WPO_ARRAY_REUSE_ENTRY": "bad"}),
              contextlib.redirect_stdout(io.StringIO())):
            self.data = wpo_storage.measure(self.work, "nbody", True, array_reuse_entry=True)
        self.data = json.loads(json.dumps(self.data))
        self.assertEqual(self.data["blocks_ms"], [])
        self.assertEqual(self.data["median_ms"], {})
        self.report = dict(revision=REVISION, compiler=COMPILER, sha256=hashes["bender"],
                           platform="synthetic", cc="synthetic", workloads={"nbody": self.data})
        times = dict(wpo=4.0, off=3.0, on=2.0, c=1.0)
        blocks = []
        for i in range(4):
            order = [TIME_ARMS[(i + j) % 4] for j in (0, 1, 3, 2)]
            blocks.extend({arm: times[arm] for arm in launch} for launch in (order, order[::-1]))
        self.data.update(blocks_ms=blocks, median_ms=times, wins=8)
        self.destination = self.root / "rows.csv"

    def process(self, cmd, *, env, cwd, stdin, **kwargs):
        self.assertEqual(cwd, self.work)
        off_on = {key.removeprefix("BENDER_WPO_ARRAY_REUSE"): env[key]
                  for key in ("BENDER_WPO_ARRAY_REUSE", "BENDER_WPO_ARRAY_REUSE_ENTRY") if key in env}
        if "-o" in cmd:
            target = cmd[-2] if cmd[-1] == "-lm" else cmd[-1]
            arm = target.name
            mode, _, probe = arm.partition("-")
            if mode == "c":
                self.assertIn(self.work / "nbody.c", cmd)
                self.assertFalse(off_on)
            else:
                self.assertIn(self.work / "nbody.ben", cmd)
                self.assertEqual(off_on, {"": "0" if mode == "wpo" else "1", "_ENTRY": str(int(mode == "on"))})
                if probe:
                    self.assertIn("--aot", cmd)
                    self.assertIn("-DBENDER_NATIVE_LOOP_STRIP_PROBE", cmd)
                else:
                    self.assertIn("--wpo", cmd)
                    self.assertNotIn("--no-wpo", cmd)
                generated = self.work / (arm + "-native/native.c")
                generated.parent.mkdir()
                generated.write_bytes(CODES[mode])
            target.write_bytes(arm.encode())
            self.invocations.append(("build", arm))
            return subprocess.CompletedProcess(cmd, 0, b"", b"")
        arm, n = cmd[0].name, cmd[-1]
        self.assertFalse(off_on)
        self.invocations.append((arm, n))
        log = f"array-reuse: reused={int(n) + int(arm == 'on-probe')}\n".encode() if arm.endswith("-probe") else b""
        return subprocess.CompletedProcess(cmd, 0, self.output[n], log)

    def write(self):
        (self.root / "build.json").write_text(json.dumps(self.build))
        (self.root / "storage/results.json").write_text(json.dumps(self.report))
        with contextlib.redirect_stdout(io.StringIO()) as printed:
            export(self.root, self.destination, array_reuse_entry=True)
        return printed.getvalue()

    def rejected(self):
        with self.assertRaises(ValueError):
            self.write()
        self.assertFalse(self.destination.exists())

    def test_runner_receipts_export_with_different_counts(self):
        actual = self.write()
        self.assertIn("'off': {'1000': 1000, '5000000': 5000000}", actual)
        self.assertIn("'on': {'1000': 1001, '5000000': 5000001}", actual)
        rows = self.destination.read_text().splitlines()
        self.assertEqual(33, len(rows))
        self.assertEqual(f"{REVISION},array-reuse-entry-nbody,5000000,1,1,wpo,4.000000", rows[1])
        self.assertEqual([("build", arm) for arm in ("off-probe", "on-probe", *TIME_ARMS)],
                         [call for call in self.invocations if call[0] == "build"])
        for arm in (*TIME_ARMS, "off-probe", "on-probe"):
            for n in SIZES:
                self.assertIn((arm, str(n)), self.invocations)

    def test_reject_receipt_tampering(self):
        b = self.data["builds"]
        for record, field, modified in [
            (self.data, "events", {"off": self.data["events"]["off"]}),
            (self.data, "large", 5000000.0), (self.data["events"]["off"], "1000", 1001),
            (self.data, "wins", True), (self.data, "blocks_ms", self.data["blocks_ms"][::-1]),
            (b["off-probe"], "settings", b["on-probe"]["settings"]),
            (b["on-probe"], "entry_sites", 0), (b["off"], "sites", 2), (b["wpo"], "sites", True),
            (b["off-probe"], "binary", b["off"]["binary"]),
            (self.build, "commands", BUILD_COMMANDS[:-1] + [
                MAKE + ["bench-wpo-storage", 'ARGS=--out "$$SPEC_RESULTS/storage" --array-reuse']]),
        ]:
            with self.subTest(field=field, modified=modified):
                previous, record[field] = record[field], modified
                self.rejected()
                record[field] = previous

    def test_reject_changed_raw_artifacts(self):
        for relative in ("nbody.ben", "nbody.c", "off", "on-probe", "c.log", "on-native/native.c",
                         "off-probe-native/native.c", "reuse-off-1000.log", "reuse-on-5000000.log",
                         "output-off-probe-5000000.out", "output-wpo-1000.out"):
            with self.subTest(file=relative):
                path = self.work / relative
                original = path.read_bytes()
                path.write_bytes(original + b"!")
                self.rejected()
                path.write_bytes(original)

    def test_reject_rehashed_incorrect_evidence(self):
        b = self.data["builds"]
        mutations = [
            ("off-probe-native/native.c", b["off-probe"], "native", CODES["off"] + b"/* drift */"),
            ("on-probe-native/native.c", b["on-probe"], "native", CODES["on"] + b"/* drift */"),
            ("wpo-native/native.c", b["wpo"], "native", CODES["off"]),
            ("off-native/native.c", b["off"], "native", CODES["on"]),
            ("on-native/native.c", b["on"], "native", ENTRY_GUARD + CODES["off"]),
            ("on-probe-native/native.c", b["on-probe"], "native", CODES["on"].replace(ENTRY_GUARD, b"")),
            ("on-probe-native/native.c", b["on-probe"], "native",
             CODES["on"].replace(b"NXLS_BYTES();", b"ignore_alias();")),
            ("nbody.c", b["c"], "source", b"not the canonical C source"),
            ("output-c-1000.out", self.data["outputs"]["c"], "1000", b"incorrect stdout"),
        ]
        for arm in ("off", "on"):
            for n in SIZES:
                mutations.append((f"reuse-{arm}-{n}.log", self.data["probe_logs"][arm], str(n),
                                  b"array-reuse: reused=0\n"))
        for relative, record, field, modified in mutations:
            with self.subTest(file=relative):
                path = self.work / relative
                original = path.read_bytes()
                old_digest, record[field] = record[field], sha256(modified)
                path.write_bytes(modified)
                self.rejected()
                path.write_bytes(original)
                record[field] = old_digest


class ArrayReuseEntryWiringTest(unittest.TestCase):
    def test_modes_are_mutually_exclusive(self):
        for script, args in [
            ("bench/wpo_storage.py", ["--out", "unused"]),
            ("bench/wpo_spec_report.py", ["unused", "unused.csv"]),
            ("test/wpo-spec-clean.py", ["--out", "unused"]),
        ]:
            cmd = [sys.executable, "-B", ROOT / script, *args, "--array-reuse-entry", "--array-reuse"]
            with self.subTest(script=script):
                result = subprocess.run(cmd, capture_output=True, text=True)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn("not allowed with argument", result.stderr)

    def test_clean_mode_records_measure_and_verify_only_commands(self):
        main = runpy.run_path(str(ROOT / "test/wpo-spec-clean.py"))["main"]
        for measure in (False, True):
            with self.subTest(measure=measure), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                checkout = root / "checkout"
                checkout.mkdir()
                out = root / "results"
                cmds = []

                def fake_make(cmd, *, check, env):
                    cmds.append(cmd)
                    if cmd[-1] == "all":
                        (checkout / "build").mkdir()
                        for name in ("bender", "libbender.a", "bender.h"):
                            (checkout / "build" / name).write_text(name)

                def fake_get(cmd, *, text=False, env=None):
                    return {"--porcelain": b"", "HEAD": REVISION, "--format=%h": REVISION[:9],
                            "-v": COMPILER}[cmd[-1]]

                argv = ["wpo-spec-clean.py", "--array-reuse-entry", "--out", str(out)]
                if measure:
                    argv.append("--measure")
                with (patch.dict(main.__globals__, ROOT=checkout), patch.object(os, "chdir"),
                      patch.object(subprocess, "check_output", fake_get), patch.object(subprocess, "run", fake_make),
                      patch.object(sys, "argv", argv), contextlib.redirect_stdout(io.StringIO())):
                    main()
                expected = copy.deepcopy(BUILD_COMMANDS)
                if not measure:
                    expected[-1][-1] += " --verify-only"
                self.assertEqual(cmds, expected)
                self.assertEqual(json.loads((out / "build.json").read_text())["commands"], expected)
