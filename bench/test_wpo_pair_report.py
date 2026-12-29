"""AI-authored offline tests with a relocated, synthetic macOS arm64 capture."""
import copy
import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
import shlex
import tempfile
import unittest
from unittest.mock import patch

from wpo_pair_count import AOT_FLAGS, ARMS, CHECKSUM, METAL, N, NO_TELEMETRY, RET, orders
from wpo_pair_report import export, main, verify


REVISION = "ea5c5790dae384e1232942289c3c9ccf16857cfb"
ORIGINAL_ROOT = PurePosixPath("/Users/example/source tree")
ORIGINAL_OUT = PurePosixPath("/Users/example/old capture")
CC = "/Applications/Some Toolchain's Clang/bin/clang"
SITES = dict(zip(RET, ("11", "12", "13")))


def put(path, body):
    path.parent.mkdir(parents=True, exist_ok=True)
    raw = body.encode("utf-8") if isinstance(body, str) else body
    path.write_bytes(raw)
    return hashlib.sha256(raw).hexdigest()


class Fixture:
    def __init__(self, root, joined=False):
        self.joined = joined
        self.source = "bench/join-length" if joined else "bench/pair-count"
        self.capture = root / "relocated"
        self.source_root = root / "sources"
        self.runtime = root / "runtime"
        self.compiler = root / "retained clang"
        self.results = self.capture / "results.json"
        self.destination = root / "report.csv"
        compiler_hash = put(self.compiler, "synthetic compiler\n")
        prefix = shlex.join([CC, "--no-default-config"])
        recorder = self.evidence(
            "record-cc",
            f"#!/bin/sh\nset -eu\nprintf '%s\\0' {prefix} \"$@\" '' >> \"$PAIR_COUNT_CC_TRACE\"\n"
            f"exec {prefix} \"$@\"\n",
        )
        self.report = dict(
            revision=REVISION, version=f"1.0.0-{REVISION[:9]}", calls_per_function=N, checksum=CHECKSUM,
            platform="macOS-26.6.2-arm64-arm-64bit-Mach-O",
            compiler=dict(path=CC, sha256=compiler_hash, version="Apple clang version 21.0.0",
                          target="arm64-apple-darwin25.6.0", recorder=recorder),
            runtime={name: put(self.runtime / name, f"synthetic {name}\n")
                     for name in ("bender", "libbender.a", "bender.h")},
            sources={name: put(self.source_root / self.source / name, f"synthetic {name}\n")
                     for name in ("control.ben", "control.c", "control.lisp", "control.ss")},
            settings=dict(BENDER_JIT="off", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
                          BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_NO_PROFILE="1",
                          BENDER_SHARED_STACKS="0", BENDER_TOOLS=str(ORIGINAL_ROOT / "tools")),
            builds={}, commands=[],
        )
        self.compiler_and_commands()
        samples = []
        for block, order in enumerate(orders(), 1):
            times = [float(block + 1), 3.0, 3.0, 2.0, 4.0, 5.0]
            samples.append(dict(revision=REVISION, block=block, iterations=N, checksum=CHECKSUM,
                                order=" ".join(order), **{f"{arm}_ms": t for arm, t in zip(ARMS, times)}))
        self.report.update(samples=samples, median_ms=dict(zip(ARMS, (7.5, 3.0, 3.0, 2.0, 4.0, 5.0))),
                           wins=dict(native=10, wpo=0, c=0, sbcl=12, chez=12))
        self.write_report()
        self.write_timings()

    def evidence(self, name, body):
        return dict(path=name, sha256=put(self.capture / name, body))

    def command(self, *argv, **settings):
        self.report["commands"].append(dict(argv=list(map(str, argv)), settings=settings))

    def linked(self, name, sites):
        exe = ORIGINAL_OUT / name
        self.command("/usr/bin/objdump", "-d", "--disassemble-zeroes", "--no-show-raw-insn", "--section=__text", exe)
        lines = [f"{exe}:\tfile format mach-o arm64", "", "Disassembly of section __TEXT,__text:", "",
                 "0000000100000340 <_main>:", "100000340: ret"]
        linked_pairs = {}
        for i, (site, tag) in enumerate(sites.items(), 1):
            address = 0x100000340 + i * 4
            symbol = f"_nx_join_{tag}" if self.joined else f"_nx_pair_count_{tag}"
            lines.extend([f"{address:016x} <{symbol}>:", f"{address:x}: ret"])
            linked_pairs[site] = dict(symbol=symbol, address=f"{address:016x}", instructions=1)
        return dict(binary=put(self.capture / name, f"synthetic Mach-O {name}\n"),
                    disassembly=self.evidence(f"{name}.disassembly", "\n".join(lines) + "\n"),
                    linked_pairs=linked_pairs)

    def compiler_and_commands(self):
        root, out = ORIGINAL_ROOT, ORIGINAL_OUT
        build, source = root / "build", root / self.source
        join_pcs = {"pair-count": 9, "pair-observe": 11, "pair-sum": 12}
        self.command(CC, "--no-default-config", "--version")
        self.command(CC, "--no-default-config", "-dumpmachine")
        prefix = [CC, "--no-default-config", *AOT_FLAGS]
        tags = ['-DBENDER_AOT_SRC_HASH="abcd"', '-DBENDER_AOT_PATH_TAG="0123"']
        include = ["-I", str(build), "-I", str(root / "src/include")]
        tail = [str(build / "libbender.a"), *METAL, "-framework", "IOSurface", "-lm", "-lpthread", "-o"]
        for arm in ("native", "wpo", "count", "probe"):
            exe, generated = out / arm, out / f"{arm}-native"
            active = arm in ("count", "probe")
            switches = (dict(BENDER_WPO_PAIR_JOINS="1", BENDER_WPO_JOIN_LENGTH=str(int(active)))
                        if self.joined else dict(BENDER_WPO_PAIR_COUNT=str(int(active))))
            self.command(build / "bender", "build", source / "control.ben", "--no-jit", "--no-pgo",
                         "--no-incremental", "--no-wpo" if arm == "native" else "--wpo", "-o", exe,
                         **switches, BENDER_WPO_AOT_MACHINE="1",
                         BENDER_WPO_SITES="1" if arm == "probe" else "0",
                         XDG_CACHE_HOME=str(out / f"{arm}-cache"), CC=str(out / "record-cc"),
                         PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
            sites = SITES if active else {}
            code = log = ""
            for name, ident in sites.items():
                if self.joined:
                    kind = "JOIN"
                    log += f"wpo-machine-join {ident} {name} return={join_pcs[name]} fields=2 sites=2\n"
                else:
                    kind = "PAIR_COUNT"
                    pc, length = RET[name]
                    log += f"wpo-machine-pair-count {ident} {name} return={pc} length={length}\n"
                code += f"#define NX_{kind}_FRAME_{ident} 1\n"
                event = f"bender_native_work_event(d,{ident},BENDER_WORK_MACHINE_HIT); " if arm == "probe" else ""
                code += f"static __attribute__((noinline)) int nx_{kind.lower()}_{ident}() {{ {event}return 0; }}\n"
            pre = [CC, "--no-default-config", "-E", "-P", *include, str(generated / "native-capability-probe.c")]
            argv = [*prefix, *([NO_TELEMETRY] if arm != "probe" else []), *tags, *include,
                    str(exe.with_suffix(".c")), str(generated / "native.c"), *tail, str(exe)]
            trace = self.evidence(f"{arm}.compiler-argv", "\0\0".join(["\0".join(pre), "\0".join(argv), ""]))
            self.report["builds"][arm] = dict(
                **self.linked(arm, sites), sites=sites, compile_argv=argv, compiler_trace=trace,
                log=self.evidence(f"{arm}.log", log),
                native=put(self.capture / f"{arm}-native/native.c", f"/* generated */\n{code}"),
                launcher=put(self.capture / f"{arm}.c", f"/* generated launcher {arm} */\n"),
            )
        witness = "test/c/wpo-pair-count-census.c"
        census_tags = [f"-D{prefix}_TAG=nx_{ident}" for prefix, ident in zip(("COUNT", "OBSERVE", "SUM"),
                                                                           SITES.values())]
        census = out / "census"
        argv = [*prefix, *tags, *include, "-UNDEBUG", "-I", str(out / "probe-native"), *census_tags,
                str(out / "count.c"), str(root / witness), *tail, str(census)]
        self.command(*argv)
        hits = 2 * N
        counts = {name: dict(hits=hits, misses=0, ops=hits * pc, retired=[hits] * pc + [0])
                  for name, (pc, _) in RET.items()}
        if self.joined:
            for name, pc in join_pcs.items():
                pcs = [hits] + [N] * 4 + [N] * 3 + [hits] * (pc - 8) + [0]
                counts[name].update(ops=sum(pcs), retired=pcs)
        log = "".join(f"pair-count-census {name} {hits} 0 0 0 {count['ops']} "
                      + " ".join(map(str, count["retired"])) + "\n" for name, count in counts.items())
        self.report["probe"] = dict(
            **self.linked("census", SITES), compile_argv=argv, counts=counts,
            source=put(self.source_root / witness, "synthetic census witness\n"),
            log=self.evidence("census.log", log),
        )
        self.command(CC, "--no-default-config", "-std=c11", "-O3", "-ffp-contract=off", "-fno-fast-math",
                     source / "control.c", "-o", out / "c")
        self.report["builds"]["c"] = self.linked("c", {})
        self.command(build / "bender", "--no-jit", source / "control.ben", N)
        self.command(census, N)
        launch = {arm: [out / arm, N] for arm in ARMS[:4]}
        launch.update(sbcl=["sbcl", "--noinform", "--no-userinit", "--no-sysinit",
                            "--script", source / "control.lisp", N],
                      chez=["/opt/homebrew/bin/chez", "--script", source / "control.ss", N])
        if self.joined:
            self.command(build / "bender", "--no-jit", source / "control.ben", "--check")
            for args in launch.values():
                self.command(*args[:-1], "--check")
        for order in (ARMS, *orders()):
            for arm in order:
                self.command(*launch[arm])

    def write_report(self):
        self.results.write_text(json.dumps(self.report), encoding="utf-8")

    def write_timings(self):
        with (self.capture / "timings.csv").open("w", encoding="utf-8", newline="") as stream:
            rows = self.report["samples"]
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)


class PairReportTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="pair-report-")
        self.addCleanup(temp.cleanup)
        self.fixture = Fixture(Path(temp.name))

    def assert_invalid(self, pattern):
        f = self.fixture
        f.write_report()
        with self.assertRaisesRegex(ValueError, pattern):
            export(f.capture, f.destination, source_root=f.source_root)
        self.assertFalse(f.destination.exists())

    def test_joined_capture_requires_distinct_flags_and_arm_checks(self):
        f = Fixture(self.fixture.capture.parent / "joined", joined=True)
        main(["--joined", str(f.capture), str(f.destination), "--source-root", str(f.source_root)])
        self.assertEqual(len(f.destination.read_text().splitlines()), 73)
        with self.assertRaises((ValueError, OSError)):
            verify(f.capture, source_root=f.source_root)
        commands = f.report["commands"]
        for command in commands:
            original = copy.deepcopy(command)
            if command["argv"][-1] == "--check":
                command["argv"][-1] = str(N)
            elif "BENDER_WPO_JOIN_LENGTH" in command["settings"]:
                command["settings"]["BENDER_WPO_JOIN_LENGTH"] = "invalid"
            else:
                continue
            f.write_report()
            with self.assertRaises(ValueError):
                verify(f.capture, source_root=f.source_root, joined=True)
            command.update(original)

    def test_verify_and_export_relocated_capture(self):
        f = self.fixture
        with patch("subprocess.run", side_effect=AssertionError("verification must be offline")):
            main([str(f.capture), "--source-root", str(f.source_root), "--revision", REVISION])
            self.assertFalse(f.destination.exists())
            main([str(f.capture), str(f.destination), "--source-root", str(f.source_root),
                  "--runtime-dir", str(f.runtime), "--compiler-file", str(f.compiler)])
        with f.destination.open(encoding="utf-8", newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 72)
        self.assertEqual([(int(row["block"]), int(row["position"]), row["arm"]) for row in rows],
                         [(block, position, arm) for block, order in enumerate(orders(), 1)
                          for position, arm in enumerate(order, 1)])
        count = next(row for row in rows if row["arm"] == "count")
        self.assertEqual((count["median_ms"], count["count_wins_vs_arm"], count["pair-sum_instructions"]),
                         ("3.0", "", "1"))
        wpo = next(row for row in rows if row["arm"] == "wpo")
        self.assertEqual((wpo["count_wins_vs_arm"], wpo["pair-sum_instructions"]), ("0", "0"))
        with self.assertRaises(FileExistsError):
            export(f.capture, f.destination, source_root=f.source_root)

    def test_sample_and_summary_tampering(self):
        report = copy.deepcopy(self.fixture.report)
        edits = [
            (("samples", 0, "order"), " ".join(reversed(ARMS)), "launch order"),
            (("samples", 0, "revision"), "0" * 40, "unexpected revision"),
            (("samples", 0, "block"), True, "unexpected revision"),
            (("samples", 0, "checksum"), 0, "checksum"),
            (("samples", 0, "wpo_ms"), float("nan"), "elapsed ms"),
            (("samples", 0, "count_ms"), True, "elapsed ms"),
            (("samples", 0, "count_ms"), 5, "timings.csv disagrees"),
            (("samples",), report["samples"][:-1], "12 timing blocks"),
            (("revision",), "0" * 40, "revision/version"),
            (("median_ms", "native"), 6.5, "median_ms"),
            (("wins", "wpo"), 12, "paired wins"),
            (("wins", "c"), False, "paired wins"),
        ]
        for keys, value, pattern in edits:
            with self.subTest(keys=keys, value=value):
                self.fixture.report = copy.deepcopy(report)
                current = self.fixture.report
                for key in keys[:-1]:
                    current = current[key]
                current[keys[-1]] = value
                self.assert_invalid(pattern)
        self.fixture.report = report
        self.fixture.write_report()
        with self.assertRaisesRegex(ValueError, "expected revision"):
            verify(self.fixture.capture, source_root=self.fixture.source_root, revision="0" * 40)

    def test_incomplete_or_conflicting_timings_files(self):
        f = self.fixture
        path = f.capture / "timings.csv"
        lines = path.read_bytes().splitlines(keepends=True)
        for data, error in (
            ([], "columns"), (lines[:-1], "timings.csv disagrees"),
            ([*lines, lines[1]], "extra timing rows"), ([lines[0], *reversed(lines[1:])], "timings.csv disagrees"),
        ):
            with self.subTest(error=error):
                path.write_bytes(b"".join(data))
                self.assert_invalid(error)
        path.unlink()
        self.assert_invalid("missing capture artifact: timings.csv")

    def test_command_order_and_settings(self):
        f = self.fixture
        commands = copy.deepcopy(f.report["commands"])
        for index in (0, 2, -1):
            with self.subTest(index=index):
                f.report["commands"] = copy.deepcopy(commands)
                f.report["commands"][index]["settings"]["BENDER_JIT"] = "on"
                self.assert_invalid("command")
        f.report["commands"] = [*commands, commands[-1]]
        self.assert_invalid("extra commands")
        f.report["commands"] = [*commands[:-2], commands[-1], commands[-2]]
        self.assert_invalid("command")

    def test_artifact_hashes_and_required_coverage(self):
        f = self.fixture
        for name in ("record-cc", "count", "count.log", "wpo.compiler-argv", "native.c",
                     "count-native/native.c", "probe.disassembly", "c", "census", "census.log"):
            with self.subTest(name=name):
                path = f.capture / name
                data = path.read_bytes()
                try:
                    path.write_bytes(data + b"tampering")
                    self.assert_invalid("SHA-256 mismatch")
                    path.unlink()
                    self.assert_invalid("missing capture artifact")
                finally:
                    path.write_bytes(data)
        f.report["builds"].pop("wpo")
        self.assert_invalid("builds: unexpected fields")

    def test_source_runtime_and_compiler_hashes(self):
        f = self.fixture
        for path, options in (
            (f.source_root / "bench/pair-count/control.ss", {}),
            (f.source_root / "test/c/wpo-pair-count-census.c", {}),
            (f.runtime / "bender.h", dict(runtime_dir=f.runtime)),
            (f.compiler, dict(compiler_file=f.compiler)),
        ):
            with self.subTest(path=path):
                original = path.read_bytes()
                try:
                    path.write_bytes(b"tampering")
                    with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                        verify(f.capture, source_root=f.source_root, **options)
                finally:
                    path.write_bytes(original)

    def test_rehashed_compiler_trace_and_flags(self):
        f = self.fixture
        build = f.report["builds"]["count"]
        path = f.capture / "count.compiler-argv"
        data = path.read_bytes()
        build["compiler_trace"] = f.evidence(path.name, data.replace(b"-O3", b"-O2"))
        self.assert_invalid("trace disagrees")
        build["compile_argv"] = [arg.replace("-O3", "-O2") for arg in build["compile_argv"]]
        self.assert_invalid("unexpected AOT compile or link arguments")
        build["compile_argv"] = [arg.replace("-O2", "-O3").replace('="abcd"', '="ffff"')
                                 for arg in build["compile_argv"]]
        build["compiler_trace"] = f.evidence(path.name, data.replace(b'="abcd"', b'="ffff"'))
        self.assert_invalid("conditions differ across arms")

    def test_rehashed_linked_evidence(self):
        f = self.fixture
        build = f.report["builds"]["count"]
        body = build["linked_pairs"]["pair-sum"]
        body["instructions"] = True
        self.assert_invalid("linked body receipt disagrees")
        body["instructions"] = 1
        path = f.capture / "count.disassembly"
        text = path.read_bytes()
        build["disassembly"] = f.evidence(path.name, text.replace(b"_nx_pair_count_13", b"_nx_pair_count_99"))
        self.assert_invalid("linked pair-count symbols")
        build["disassembly"] = f.evidence(path.name, text.replace(b"/count:", b"/wpo:", 1))
        self.assert_invalid("different linked image")
        build["disassembly"] = f.evidence(path.name, text)
        build["binary"] = put(f.capture / "count", (f.capture / "wpo").read_bytes())
        self.assert_invalid("distinct linked images")

    def test_rehashed_site_and_body_evidence(self):
        f = self.fixture
        build = f.report["builds"]["probe"]
        path = f.capture / "probe.log"
        original = path.read_bytes()
        build["log"] = f.evidence(path.name, original.replace(b"length=2", b"length=0", 1))
        self.assert_invalid("site coverage")
        build["log"] = f.evidence(path.name, original)
        path = f.capture / "probe-native/native.c"
        original = path.read_bytes()
        build["native"] = put(path, original.replace(b"return 0;", b"return 1;", 1))
        self.assert_invalid("differ outside the work events")
        build["native"] = put(path, original.replace(b"NX_PAIR_COUNT_FRAME_11", b"NX_PAIR_COUNT_FRAME_99"))
        self.assert_invalid("unexpected generated bodies")

    def test_rehashed_census_and_compile_inputs(self):
        f = self.fixture
        probe = f.report["probe"]
        probe["counts"]["pair-count"]["misses"] = False
        self.assert_invalid("counts disagree")
        probe["counts"]["pair-count"]["misses"] = 0
        path = f.capture / "census.log"
        original = path.read_bytes()
        probe["log"] = f.evidence(path.name, original.replace(b" 0 0 0 ", b" 0 1 0 ", 1))
        self.assert_invalid("pair-count-census")
        probe["log"] = f.evidence(path.name, original)
        probe["compile_argv"] = [arg.replace("/count.c", "/probe.c") for arg in probe["compile_argv"]]
        self.assert_invalid("incorrect compile inputs or flags")

    def test_duplicate_keys_and_evidence_paths(self):
        f = self.fixture
        f.results.write_text('{"revision": "duplicate", ' + f.results.read_text(encoding="utf-8")[1:],
                             encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate JSON key"):
            verify(f.capture, source_root=f.source_root)
        f.report["probe"]["log"]["path"] = "../census.log"
        self.assert_invalid("unexpected evidence path")


if __name__ == "__main__":
    unittest.main()
