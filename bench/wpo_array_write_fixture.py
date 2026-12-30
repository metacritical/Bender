"""AI-authored synthetic array-write captures for the offline evidence tests."""

from itertools import count
import json
import math
import os
from pathlib import Path, PurePosixPath
import subprocess
import tempfile
from unittest.mock import patch

import wpo_array_write as bench
from wpo_pair_count import AOT_FLAGS, CC_OPTIONS, METAL, NO_TELEMETRY


REVISION = "5d7cd0528f958d6166bdda9fb0a8801eef0fd1c6"
VERSION = "2.0.0-5d7cd0528"
TOOLCHAIN = {name: "a" * 64 for name in bench.transfer.TOOLCHAIN}
GAMES = {n: bench.CANONICAL[f"fannkuch.{n}.expected"][0].read_bytes() for n in bench.SIZES}
ORIGINAL_ROOT = PurePosixPath("/original checkout")
ORIGINAL_OUT = PurePosixPath("/original capture")
CC = "/usr/bin/cc"
OBJDUMP = "/usr/bin/objdump"

FORWARD_GATE = b"bender_native_array_write_ok(f, nxcallee_, &nx_1_code, 2, nxsp_)"
FORWARD_CALL = (b"if (!nx_wpo_unboxed_1(bender_unwrap_array(nxarg0_), bender_unwrap_array(nxarg1_),\n"
                b"    &nxpc_, &polls, &result)) NX_BOUNDARY(1);\n")
FORWARD_PATH = (b"L1:;\n{ " + bench.I32_FORWARD_MARKER + b"\n"
                b"if (!nx_wpo_chain_fp_ok() || !bender_native_poll_room(1) ||\n"
                b"    !" + FORWARD_GATE + b") NX_BOUNDARY(1);\n"
                b"double result; int32_t polls;\n" + FORWARD_CALL +
                b"bender_native_poll_consume(polls);\n"
                b"s[2] = bender_wrap_number(result); NX_TICK(); NX_RETIRE(2);\n"
                b"NX_WPO_LENGTH_HIT(); NX_WPO_WRITE_HIT(); NX_WPO_I32_HIT();\n"
                b"goto L3; }\n")


class CaptureFixture:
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
        write_arms = ("on", "i32", "regions", "full-write", "i32-bounds", "i32-exact", "i32-entry", "i32-forward")
        signed_arms = {
            bench.REGIONS: ("on", "i32"),
            bench.FULL_WRITE: ("on", "full-write"),
            bench.I32_BOUNDS: ("on", "i32-bounds"),
            bench.I32_EXACT: ("on", "i32-exact"),
            bench.I32_ENTRY: ("on", "i32-entry"),
            bench.I32_FORWARD: ("on", "i32-forward"),
        }.get(self.shared, ("i32",))
        full_write_arms = {
            bench.FULL_WRITE: ("full-write",), bench.I32_BOUNDS: ("on", "i32-bounds"),
            bench.I32_EXACT: ("on", "i32-exact"),
            bench.I32_ENTRY: ("on", "i32-entry"),
            bench.I32_FORWARD: ("on", "i32-forward"),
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
            if arm.removesuffix("-probe") == "i32-forward":
                helper = helper.replace("100000330:\tret", "100000330:\tbl\t0x100000334 <_nx_wpo_unboxed_1>")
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
            self.assertNotIn(bench.I32_FORWARD_SWITCH, env)
            stderr = b"native_init: registered 1 wrappers\n" if arm != "c" else b""
            if arm.endswith("-probe"):
                stderr += b"wpo-unboxed boxed=0 strip=0\n"
                mode = arm.removesuffix("-probe")
                if mode in write_arms:
                    hits = math.factorial(n) - int(self.shared and n == 10)
                    stderr += f"wpo-unboxed write={hits}\nwpo-unboxed length={hits}\n".encode()
                    if mode == "i32-forward":
                        stderr += f"wpo-unboxed forward={hits - 1}\n".encode()
                    if mode in signed_arms:
                        stderr += f"wpo-unboxed i32={hits}\n".encode()
                    if ((arm == "i32-probe" and self.shared == bench.REGIONS) or
                            (arm == "regions-probe" and self.shared == bench.REGIONS_F64)):
                        stderr += f"wpo-unboxed result={hits} recovered=0\n".encode()
            elif self.i32 or self.shared == bench.REGIONS_F64:
                delays = {"off": 2, "on": 0, "i32": 1, "regions": 1, "full-write": 1,
                          "i32-bounds": 1, "i32-exact": 1, "i32-entry": 1, "i32-forward": 1, "c": 0}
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
            self.shared == bench.I32_ENTRY and arm in ("on", "i32-entry")) or (
            self.shared == bench.I32_FORWARD and arm in ("on", "i32-forward"))
        self.assertEqual(env.get(bench.I32_EXACT_SWITCH), "1" if exact else None)
        entry = (self.shared == bench.I32_ENTRY and arm == "i32-entry") or (
            self.shared == bench.I32_FORWARD and arm in ("on", "i32-forward"))
        self.assertEqual(env.get(bench.I32_ENTRY_SWITCH), "1" if entry else None)
        forward = self.shared == bench.I32_FORWARD and arm == "i32-forward"
        self.assertEqual(env.get(bench.I32_FORWARD_SWITCH), "1" if forward else None)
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
                if forward:
                    raw += FORWARD_PATH + b"L2:;\n"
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
                    arity, target = (b"2", b"&nx_1_code") if self.shared == bench.I32_FORWARD else (b"3", b"&d")
                    raw += (b"/* WPO nonallocating i32 entry */\n"
                            b"if (nxargc_ == " + arity + b" && bender_native_array_write_ok(f, nxcallee_, " + target +
                            b", nxargc_, sp)) {\n")
                raw += b"if (nx_wpo_unboxed_1(x)) {}\n"
                if entry:
                    raw += b"}\n"
                raw += b"NX_BOUNDARY(2);\n}\n" if forward else b"NX_BOUNDARY(1);\n}\n"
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
                                      bench.I32_FORWARD_SWITCH: "1",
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
