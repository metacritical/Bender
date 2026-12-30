"""AI-authored offline tests for the boxed array LEN capture and CSV verifier."""

from collections import Counter
import csv
import json
from pathlib import Path, PurePosixPath
import shlex
import tempfile
import unittest

import wpo_array_length as bench


LEAF_IDS = ("11", "12", "13")
MANIFEST = "14 batch\n" + "".join(f"{ident} {leaf}\n" for ident, leaf in zip(LEAF_IDS, bench.LEAVES))
MIXED = "".join(f"NX_WPO_UNBOXED_NOINLINE static int nx_wpo_unboxed_{ident}"
                "(const BenderArray *a0, double *result) {\n return 1;\n}\n" for ident in LEAF_IDS)
BOXED = "static BenderNativeStep nx_14(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {\n"
CALLS = "".join(f"  {bench.MARKER}\n  if (nx_wpo_unboxed_{ident}(item, &result)) {{}}\n"
                for ident in LEAF_IDS)
END = "  NX_BOUNDARY(0);\n}\nstatic const BenderNativeCode nx_14_code = {nx_14};\n"


def assembly(name, batch=False, leaves=False):
    symbols = ["_main"]
    if batch:
        symbols.append("_nx_14")
    if leaves:
        symbols.extend(f"_nx_wpo_unboxed_{ident}" for ident in LEAF_IDS)
    text = f"{name}:\tfile format mach-o arm64\n\nDisassembly of section __TEXT,__text:\n\n"
    for offset, symbol in enumerate(symbols):
        addr = 0x100000320 + 4 * offset
        text += f"{addr:016x} <{symbol}>:\n{addr:x}:  ret\n"
    return text


def loop_assembly(name):
    base = 0x100000320
    batch = base + 4
    targets = {ident: batch + 16 + 12 * i for i, ident in enumerate(LEAF_IDS)}
    text = f"{name}:\tfile format mach-o arm64\n\nDisassembly of section __TEXT,__text:\n\n"
    text += f"{base:016x} <_main>:\n{base:x}:  ret\n{batch:016x} <_nx_14>:\n"
    for i, (ident, target) in enumerate(targets.items()):
        text += f"{batch + 4*i:x}:  bl 0x{target:x} <_nx_wpo_unboxed_{ident}>\n"
    text += f"{batch + 12:x}:  ret\n"
    for ident, target in targets.items():
        text += (f"{target:016x} <_nx_wpo_unboxed_{ident}>:\n{target:x}:  fadd d0, d0, d1\n"
                 f"{target + 4:x}:  cbnz x0, 0x{target:x} <_nx_wpo_unboxed_{ident}>\n"
                 f"{target + 8:x}:  ret\n")
    return text


class ParserTests(unittest.TestCase):
    def test_schedule(self):
        rows = list(bench.orders())
        self.assertEqual(len(rows), 12)
        for row in rows:
            self.assertCountEqual(row, bench.ARMS)
        for position in zip(*rows):
            self.assertEqual(Counter(position), Counter(dict.fromkeys(bench.ARMS, 2)))
        pairs = Counter(pair for row in rows for pair in zip(row, row[1:]))
        self.assertEqual(pairs, Counter({(a, b): 2 for a in bench.ARMS for b in bench.ARMS if a != b}))

    def test_timing_and_checksum(self):
        # Sum doubled contributions independently to avoid division rounding.
        doubled = sum(12 * (3 if i % 2 == 0 else 5) + 14 + i - 257 for i in range(bench.N))
        self.assertEqual(doubled, 2 * bench.CHECKSUM)
        good = f"{bench.CHECKSUM},.125000\n".encode()
        self.assertEqual(bench.parse(good), 0.125)
        for output in (b"0,1\n", good + good, good.replace(b".125000", b"nan"),
                       good.replace(b".125000", b"1e999"), good.replace(b".125000", b"0"),
                       good.replace(b".125000", b"-0.01"), good.rstrip(), b"\xff"):
            with self.subTest(output=output), self.assertRaises(ValueError):
                bench.parse(output)

    def test_probe(self):
        self.assertEqual(bench.CALLS, 600_000)
        data = f"wpo-unboxed length={bench.MIN_HITS}\n".encode()
        self.assertEqual(bench.length_hits(data, True), 594_000)
        self.assertEqual(bench.length_hits(b"wpo-unboxed boxed=0 strip=0\n"), 0)
        for stderr in (b"", data + data, data.replace(b"594000", b"593999"),
                       data.replace(b"594000", b"600001"), data.replace(b"594000", b"not-a-number"),
                       data + b"registration refused\n"):
            with self.subTest(stderr=stderr), self.assertRaises(ValueError):
                bench.length_hits(stderr, True)
        with self.assertRaises(ValueError):
            bench.length_hits(data)

    def test_marker_and_linked_symbols(self):
        body = MIXED + BOXED + CALLS + END
        batch, sites, markers = bench.generated_sites(body, MANIFEST, True)
        self.assertEqual((batch, sites, markers), ("14", dict(zip(bench.LEAVES, LEAF_IDS)), 3))
        for changed in (body.replace("  " + bench.MARKER, "", 1),
                        body.replace("if (nx_wpo_unboxed_12", "if (nx_wpo_unboxed_11"),
                        MIXED + CALLS + BOXED + END, body.replace("static BenderNativeStep", "static int")):
            with self.subTest(body=changed), self.assertRaises(ValueError):
                bench.generated_sites(changed, MANIFEST, True)
        with self.assertRaises(ValueError):
            bench.generated_sites(body, MANIFEST, False)
        text = assembly("length", batch=True, leaves=True)
        self.assertEqual(set(bench.linked_bodies(text, Path("length"), batch, sites)), set(bench.LEAVES))
        for changed in (text.replace("_nx_wpo_unboxed_12", "_nx_wpo_unboxed_11"),
                        text.replace("_nx_wpo_unboxed_13", "_nx_wpo_unboxed_99"),
                        text.replace("_nx_14", "_nx_15"), text.replace("100000328:  ret", ""),
                        text.replace("mach-o arm64", "mach-o x86_64"), text.replace("length:", "other:")):
            with self.subTest(text=changed), self.assertRaises(ValueError):
                bench.linked_bodies(changed, Path("length"), batch, sites)

    def test_loop_checksum(self):
        a3, a5, right = (2, -1, 4), (1, 3, -2, 4, 7), (3, 2, 5, -1, 2)
        total = 0
        for i in range(bench.N):
            values = a3 if i % 2 == 0 else a5
            total += sum(values) + sum(x * y for x, y in zip(values, right))
            total += sum(x * (1 + i % 4) for x in values)
            self.assertEqual(bench.cyclic.checksum(i + 1), total)
        self.assertEqual(bench.LOOPS.checksum, total)
        self.assertEqual(bench.parse(f"{total},1.25\n".encode(), bench.LOOPS), 1.25)
        with self.assertRaisesRegex(ValueError, "invalid timing output"):
            bench.parse(f"{bench.CHECKSUM},1.25\n".encode(), bench.LOOPS)

    def test_loop_switches(self):
        names = ("BENDER_WPO_UNBOXED", "BENDER_WPO_UNBOXED_LENGTH",
                 "BENDER_WPO_UNBOXED_LENGTH_CFG", "BENDER_WPO_UNBOXED_LENGTH_LOOP")
        root, out = PurePosixPath("/tree"), PurePosixPath("/capture")
        for arm, values in zip(bench.LOOPS.bender_arms, ("0000", "1110", "1111")):
            with self.subTest(arm=arm):
                command = bench.build_command(root, out, arm, bench.LOOPS)
                self.assertEqual({key: command["settings"][key] for key in names}, dict(zip(names, values)))
                self.assertIn("/tree/bench/array-length/loops.ben", command["argv"])
                self.assertIn("--no-wpo" if arm == "native" else "--wpo", command["argv"])


class CaptureFixture:
    def setUp(self):
        mode = self.mode
        sandbox = tempfile.TemporaryDirectory(prefix="array-length-offline-", dir=bench.ROOT.parent)
        self.addCleanup(sandbox.cleanup)
        self.directory = Path(sandbox.name).resolve()
        self.root, self.out = PurePosixPath("/original tree"), PurePosixPath("/original capture")
        self.cc = "/compiler/clang"
        self.revision = "1" * 40
        peers = dict(sbcl="/tools/sbcl", chez="/tools/chez")
        prefix = shlex.join([self.cc, *bench.CC_OPTIONS])
        self.write("record-cc",
                   f"#!/bin/sh\nset -eu\nprintf '%s\\0' {prefix} \"$@\" '' >> \"$PAIR_COUNT_CC_TRACE\"\n"
                   f"exec {prefix} \"$@\"\n")
        sha = "2" * 64
        compiler = dict(path=self.cc, sha256=sha, version="Apple clang version 17.0.0",
                        target="arm64-apple-darwin25", recorder=dict(
                            path="record-cc", sha256=bench.digest(self.directory / "record-cc")))
        manifest = "14 batch\n" + "".join(f"{ident} {leaf}\n" for ident, leaf in zip(LEAF_IDS, mode.leaves))
        calls = CALLS
        if mode.loops:
            calls = calls.replace(bench.MARKER, f"{bench.MARKER}\n  {bench.cyclic.CFG_MARKER}\n"
                                  f"  {bench.cyclic.LOOP_MARKER}")
        for name in mode.sources:
            self.write(f"sources/{name}", name)
        argv = {}
        for arm in mode.bender_arms:
            image = self.out / arm
            native = self.out / f"{arm}-native/native.c"
            enabled = arm == mode.variant
            argv[arm] = [self.cc, *bench.CC_OPTIONS, *bench.AOT_FLAGS, bench.NO_TELEMETRY,
                         '-DBENDER_AOT_SRC_HASH="ab"', '-DBENDER_AOT_PATH_TAG="cd"',
                         "-I", str(self.root / "build"), "-I", str(self.root / "src/include"),
                         str(image.with_suffix(".c")), str(native), str(self.root / "build/libbender.a"),
                         *bench.METAL, "-lm", "-lpthread", "-o", str(image)]
            probe = f"{arm}-probe"
            argv[probe] = bench.probe_command(argv[arm], self.out / probe)
            self.write(f"{arm}.compiler-argv", "\0".join([*argv[arm], "", ""]))
            self.write(f"{arm}.c", "launcher")
            self.write(f"{arm}.log", "build log")
            self.write(f"{arm}-native/native-executors.txt", manifest)
            self.write(f"{arm}-native/native.c", MIXED + BOXED + calls + END if enabled else BOXED + END)
            for name in (arm, probe):
                self.write(name, name)
                self.write(f"{name}.disassembly", loop_assembly(name) if enabled and mode.loops
                           else assembly(name, batch=True, leaves=enabled))
        argv["c"] = bench.c_command(self.root, self.out, self.cc, mode)
        self.write("c", "c")
        self.write("c.disassembly", assembly("c"))

        plan = list(bench.run_plan(self.root, self.out, peers, mode))
        values = {}
        for name, _ in plan:
            elapsed = 1.25 if name.endswith(f"-{mode.variant}") else 2.5
            stdout = "ok\n" if name.startswith("check-") else f"{mode.checksum},{elapsed}\n"
            stderr = f"wpo-unboxed length={bench.CALLS}\n" if name == f"probe-{mode.variant}" else ""
            self.write(f"runs/{name}.out", stdout)
            self.write(f"runs/{name}.err", stderr)
            values[name] = bench.run_result(self.directory, name, stdout.encode(), stderr.encode(), mode)
        summary = bench.summarize(self.revision, values, mode)
        (self.directory / "timings.csv").write_bytes(bench.timing_csv(summary["samples"], mode))
        self.report = dict(revision=self.revision, version="1.0.0-1111111", platform="macOS-26.0-arm64-arm-64bit",
                           root=str(self.root), out=str(self.out),
                           settings=bench.common_settings(self.root, self.out, mode),
                           runtime=dict.fromkeys(bench.RUNTIME, sha), peers=peers, compiler=compiler,
                           build_commands=[bench.build_command(self.root, self.out, arm, mode)
                                           for arm in mode.bender_arms],
                           compile_argv=argv, run_commands=dict(plan), calls=bench.CALLS,
                           linked=bench.inspect_builds(self.directory, self.root, self.out, self.cc, argv, mode),
                           files={name: bench.digest(self.directory / name)
                                  for name in bench.capture_files(plan, mode)},
                           **summary)
        self.save_report()

    def write(self, name, text):
        path = self.directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode("utf-8"))

    def save_report(self):
        self.write("results.json", json.dumps(self.report))

    def tamper(self, name, text, message, rehash=False):
        path = self.directory / name
        original = path.read_bytes()
        old_hash = self.report["files"][name]
        try:
            self.write(name, text)
            if rehash:
                self.report["files"][name] = bench.digest(path)
                self.save_report()
            with self.assertRaisesRegex(ValueError, message):
                bench.verify(self.directory, self.mode)
        finally:
            path.write_bytes(original)
            self.report["files"][name] = old_hash
            self.save_report()

class CaptureTests(CaptureFixture, unittest.TestCase):
    mode = bench.HISTORICAL

    def test_offline_export(self):
        report = bench.verify(self.directory)
        self.assertEqual(report["probe_hits"], dict(native=0, wpo=0, length=600_000))
        destination = self.directory / "verified.csv"
        bench.export_csv(report, destination)
        with destination.open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 72)
        self.assertEqual([row["arm"] for row in rows[:6]], list(next(bench.orders())))
        chosen = next(row for row in rows if row["arm"] == "length")
        self.assertEqual((chosen["median_ms"], chosen["probe_hits"], chosen["scaled-count_instructions"]),
                         ("1.25", "600000", "1"))
        self.assertEqual(next(row for row in rows if row["arm"] == "wpo")["length_wins_vs_arm"], "12")
        with self.assertRaises(FileExistsError):
            bench.export_csv(report, destination)

    def test_artifact_tampering(self):
        csv_text = (self.directory / "timings.csv").read_text()
        self.tamper("timings.csv", csv_text.replace("1.25", "9.9", 1), "SHA-256 mismatch")
        self.tamper("timings.csv", csv_text.replace("1.25", "9.9", 1), "timings.csv disagrees", rehash=True)
        self.tamper("runs/block-01-length.out", f"{bench.CHECKSUM},9.9\n", "samples disagrees", rehash=True)
        self.tamper("runs/probe-native.err", "wpo-unboxed length=600000\n", "unexpected array LEN", rehash=True)
        self.tamper("runs/check-c.out", "wrong\n", "expected ok", rehash=True)
        self.tamper("runs/check-c.out", "ok\r\n", "expected ok", rehash=True)
        text = (self.directory / "length.disassembly").read_text()
        self.tamper("length.disassembly", text.replace("_nx_wpo_unboxed_13", "_nx_wpo_unboxed_30"),
                    "missing linked", rehash=True)
        trace = (self.directory / "length.compiler-argv").read_text()
        self.tamper("length.compiler-argv", trace.replace("-O3", "-O2"),
                    "unexpected AOT compile", rehash=True)

    def test_receipt_tampering(self):
        argv = self.report["compile_argv"]["length-probe"]
        argv.remove(bench.PROBE_FLAG)
        self.save_report()
        with self.assertRaisesRegex(ValueError, "probe: compile argv mismatch"):
            bench.verify(self.directory)
        argv.insert(1 + len(bench.CC_OPTIONS), bench.PROBE_FLAG)
        self.report["run_commands"]["block-01-length"][0] = str(self.out / "length-probe")
        self.save_report()
        with self.assertRaisesRegex(ValueError, "run commands or schedule"):
            bench.verify(self.directory)


class LoopCaptureTests(CaptureFixture, unittest.TestCase):
    mode = bench.LOOPS

    def test_report_destructor_is_probe_only(self):
        text = loop_assembly("loop-probe") + "0000000100000358 <_nx_wpo_unboxed_report>:\n100000358:  ret\n"
        sites = dict(zip(self.mode.leaves, LEAF_IDS))
        leaves = bench.linked_bodies(text, Path("loop-probe"), 14, sites, self.mode)
        self.assertCountEqual(leaves, self.mode.leaves)
        with self.assertRaisesRegex(ValueError, "unexpected linked mixed length body"):
            bench.linked_bodies(text.replace("loop-probe", "loop"), Path("loop"), 14, sites, self.mode)
        with self.assertRaisesRegex(ValueError, "unexpected linked mixed length body"):
            bench.linked_bodies(text.replace("_unboxed_report", "_unboxed_99"),
                                Path("loop-probe"), 14, sites, self.mode)

    def test_shared_guard_is_not_a_leaf(self):
        text = loop_assembly("loop") + "0000000100000358 <_nx_wpo_unboxed_ok>:\n100000358:  ret\n"
        sites = dict(zip(self.mode.leaves, LEAF_IDS))
        leaves = bench.linked_bodies(text, Path("loop"), 14, sites, self.mode)
        self.assertCountEqual(leaves, self.mode.leaves)
        with self.assertRaisesRegex(ValueError, "unexpected linked mixed length body"):
            bench.linked_bodies(text.replace("_unboxed_ok", "_unboxed_99"),
                                Path("loop"), 14, sites, self.mode)

    def test_offline_export(self):
        report = bench.verify(self.directory, self.mode)
        self.assertEqual(report["probe_hits"], dict(native=0, wpo=0, loop=600_000))
        for arm in ("loop", "loop-probe"):
            bodies = report["linked"][arm]["linked_leaves"]
            self.assertCountEqual(bodies.keys(), self.mode.leaves)
            self.assertTrue(all(body["backedges"] == 1 and body["instructions"] == 3 for body in bodies.values()))
        with self.assertRaisesRegex(ValueError, "unexpected benchmark settings"):
            bench.verify(self.directory)
        destination = self.directory / "verified.csv"
        bench.export_csv(report, destination, self.mode)
        with destination.open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 72)
        self.assertEqual([row["arm"] for row in rows[:6]], list(next(bench.orders(self.mode))))
        self.assertEqual(next(row for row in rows if row["arm"] == "wpo")["loop_wins_vs_arm"], "12")
        self.assertEqual(next(row for row in rows if row["arm"] == "loop")["array-dot_instructions"], "3")

    def test_missing_loop_evidence(self):
        source = (self.directory / "loop-native/native.c").read_text()
        for marker in (bench.cyclic.CFG_MARKER, bench.cyclic.LOOP_MARKER):
            self.tamper("loop-native/native.c", source.replace(marker, "", 1),
                        "expected CFG and loop markers", rehash=True)
            self.tamper("wpo-native/native.c", BOXED + marker + END,
                        "array LEN emitted in a control", rehash=True)
        text = (self.directory / "loop.disassembly").read_text()
        self.tamper("loop.disassembly", text.replace("cbnz x0, 0x100000334", "cbnz x0, 0x10000033c"),
                    "has no backward branch", rehash=True)
        self.tamper("loop.disassembly", text.replace("bl 0x100000334", "bl 0x100000340"),
                    "boxed batch does not call", rehash=True)
        self.tamper("runs/probe-wpo.err", "wpo-unboxed length=1\n",
                    "unexpected array LEN", rehash=True)
        self.tamper("runs/probe-loop.err", "wpo-unboxed length=593999\n",
                    "array LEN probe hits", rehash=True)

    def test_missing_loop_control_switch(self):
        self.report["build_commands"][1]["settings"]["BENDER_WPO_UNBOXED_LENGTH_CFG"] = "0"
        self.save_report()
        with self.assertRaisesRegex(ValueError, "unexpected Bender build commands"):
            bench.verify(self.directory, self.mode)


if __name__ == "__main__":
    unittest.main()
