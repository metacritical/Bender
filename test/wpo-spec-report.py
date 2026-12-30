"""AI-authored standalone tests for exporting Spec and storage evidence."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bench"))
from wpo_spec_report import export
from wpo_spec_array_reuse_entry import ArrayReuseEntryReportTest, ArrayReuseEntryWiringTest

MISSING = object()
PANELS = ("valid", "range", "receiver", "result-f64", "result-array")


def records():
    def digest(label):
        return hashlib.sha256(label.encode()).hexdigest()

    revision = "e96d7a34352b4def4ec50f24917ec8d7bcdd8d07"
    compiler = f"1.0.0-dev-{revision[:9]}"
    hashes = {name: digest(name) for name in ("bender", "libbender.a", "bender.h")}
    make = ["make", "NATIVE_EXECUTORS=1"]
    build = dict(revision=revision, compiler=compiler, sha256=hashes, commands=[
        make + ["clean"], make + ["-j6", "all"],
        make + ["bench-wpo-spec-names", 'ARGS="$$SPEC_RESULTS/names.json"'],
    ])
    disabled, enabled = digest("disabled native"), digest("enabled native")
    run = dict(revision=revision, compiler=compiler, sha256=hashes["bender"],
               fixture=digest("fixture"), iterations=2_000_000,
               binaries={arm: digest(arm) for arm in ("on", "off")},
               native={"absent": disabled, "disabled": disabled, "enabled": enabled,
                       "spec-off": disabled, "wpo-off": digest("wpo-off")},
               probe=enabled, panels={})
    for name in PANELS:
        miss = name in ("receiver", "result-array")
        counts = dict(refused=2_000_001 if miss else 0, exits=0 if miss else 1, interrupts=0)
        result = name.startswith("result-")
        if not result:
            counts.update({"active": int(name == "valid"), "range-refused": int(name == "range"),
                           "generic-active": int(name == "range")})
        blocks = [dict(off=2.5, on=1.25) if i % 2 == 0 else dict(on=1.25, off=2.5)
                  for i in range(8)]
        blocks[6]["on"] = 2.5  # a tie
        blocks[7]["on"] = 3    # a loss and a JSON integer timing
        run["panels"][name] = dict(strip="nxls_nx_131_3" if result else "nxls_nx_125_1",
                                   counts=counts, blocks_ms=blocks, median_ms=dict(off=2.5, on=1.25), wins=6)
    return build, run


class ArrayInductionReportTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        (self.root / "storage").mkdir()
        build, run = records()
        build["commands"] = build["commands"][:2] + [
            ["make", "NATIVE_EXECUTORS=1", "test-wpo-array-induction"],
            ["make", "NATIVE_EXECUTORS=1", "bench-wpo-storage",
             'ARGS=--out "$$SPEC_RESULTS/storage" --array-induction']]
        (self.root / "build.json").write_text(json.dumps(build))
        times = dict(native=4, off=3, on=2, c=1)
        blocks = []
        for i in range(4):
            order = [list(times)[(i + j) % 4] for j in (0, 1, 3, 2)]
            for launch in (order, order[::-1]):
                blocks.append({a: times[a] for a in launch})
        def digest(path):
            return hashlib.sha256((ROOT / "bench/benchmarksgame" / path).read_bytes()).hexdigest()
        self.builds = {}
        for arm in (*times, "on-probe"):
            enabled = arm.startswith("on")
            self.builds[arm] = dict(source=digest("ports/c/fannkuch.c" if arm == "c" else "fannkuch.ben"), sites=int(enabled),
                native=run["native"]["enabled" if enabled else "disabled"],
                binary=hashlib.sha256(arm.encode()).hexdigest(),
                settings={"BENDER_WPO_ARRAY_INDUCTION": str(int(enabled))})
        self.builds["on-probe"]["settings"].update({"BENDER_WPO_" + name: "1" for name in (
            "TVEC_BOUNDS", "NEST", "DIRECT", "STATE", "UNBOXED", "RECURSIVE", "SCALAR", "SPEC", "PGO")})
        self.data = dict(builds=self.builds, small=7, large=10, probe="array induction accesses",
                         checks={"7": digest("expected/fannkuch.7.out"), "10": digest("expected/perf/fannkuch.10.out")},
                         events=40, blocks_ms=blocks, median_ms=times, wins=8)
        self.report = dict(revision=run["revision"], compiler=run["compiler"], sha256=run["sha256"],
                           workloads={"fannkuch": self.data})

    def write_csv(self):
        (self.root / "storage/results.json").write_text(json.dumps(self.report))
        with contextlib.redirect_stdout(io.StringIO()):
            export(self.root, self.root / "rows.csv", array_induction=True)

    def test_balanced_canonical_rows(self):
        self.write_csv()
        rows = (self.root / "rows.csv").read_text().splitlines()
        self.assertEqual(33, len(rows))
        self.assertIn(",array-induction-fannkuch,10,1,1,native,", rows[1])

    def test_ordinary_array_reuse_requires_both_input_sizes(self):
        work = self.root / "storage/nbody"
        work.mkdir()
        game = ROOT / "bench/benchmarksgame"
        build = self.root / "build.json"
        build.write_text(build.read_text().replace("array-induction", "array-reuse"))

        def digest(path):
            return hashlib.sha256(path.read_bytes()).hexdigest()

        self.report["workloads"] = {"nbody": self.data}
        self.data.update(small=1000, large=5000000, probe="ordinary array reuses", large_events=200000,
                         checks={}, probe_logs={})
        for arm, info in self.builds.items():
            info["source"] = digest(game / ("ports/c/nbody.c" if arm == "c" else "nbody.ben"))
            info["settings"]["BENDER_WPO_ARRAY_REUSE"] = info["settings"].pop("BENDER_WPO_ARRAY_INDUCTION")
            (work / arm).write_bytes(arm.encode())
            if arm != "c":
                code = work / (arm + "-native/native.c")
                code.parent.mkdir()
                code.write_text("/* array read reuse */" if arm.startswith("on") else arm)
                info["native"] = digest(code)
        for size, folder, count in ((1000, "", 40), (5000000, "perf", 200000)):
            self.data["checks"][str(size)] = digest(game / "expected" / folder / f"nbody.{size}.out")
            log = work / f"reuse-{size}.log"
            log.write_bytes(f"array-reuse: reused={count}\n".encode())
            self.data["probe_logs"][str(size)] = digest(log)

        def write():
            (self.root / "storage/results.json").write_text(json.dumps(self.report))
            with contextlib.redirect_stdout(io.StringIO()):
                export(self.root, self.root / "rows.csv", array_reuse=True)

        for key in ("events", "large_events"):
            old = self.data[key]
            self.data[key] = old + 1
            with self.assertRaises(ValueError):
                write()
            self.data[key] = old
        for name in ("on", "off-native/native.c", "reuse-1000.log", "reuse-5000000.log"):
            path = work / name
            old = path.read_bytes()
            path.write_bytes(old + b"!")
            with self.assertRaises(ValueError):
                write()
            path.write_bytes(old)
        log = work / "reuse-1000.log"
        original = log.read_bytes()
        log.write_bytes(original.replace(b"\n", b"\r\n"))
        self.data["probe_logs"]["1000"] = digest(log)
        with self.assertRaisesRegex(ValueError, "unverified reuse at N=1000"):
            write()
        log.write_bytes(original)
        self.data["probe_logs"]["1000"] = digest(log)
        write()
        rows = (self.root / "rows.csv").read_text().splitlines()
        self.assertEqual(33, len(rows))
        self.assertIn(",array-reuse-nbody,5000000,1,1,native,", rows[1])

    def test_reject_missing_execution_and_mismatched_controls(self):
        for record, field, bad in [
            (self.data, "events", 0), (self.data, "events", True), (self.data, "large", 9),
            (self.data, "checks", {}), (self.builds["c"], "source", "a" * 64),
            (self.data, "wins", 7), (self.data, "blocks_ms", self.data["blocks_ms"][::-1]),
            (self.builds["native"], "source", "f" * 64),
            (self.builds["on-probe"], "settings", self.builds["on"]["settings"]),
            (self.builds["on-probe"], "binary", self.builds["on"]["binary"]),
            (self.builds["on-probe"], "sites", 0), (self.builds["off"], "sites", 1),
            (self.builds["on"], "native", self.builds["off"]["native"]),
        ]:
            with self.subTest(field=field, bad=bad):
                previous, record[field] = record[field], bad
                with self.assertRaises(ValueError):
                    self.write_csv()
                record[field] = previous
                self.assertFalse((self.root / "rows.csv").exists())


class NamesReportTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.directory = Path(work.name)
        self.destination = self.directory / "report.csv"

    def write_records(self, build, run):
        for name, record in (("build", build), ("names", run)):
            (self.directory / f"{name}.json").write_text(json.dumps(record), encoding="utf-8")

    def export_names(self):
        with contextlib.redirect_stdout(io.StringIO()):
            export(self.directory, self.destination, names=True)

    def assert_rejected(self):
        with self.assertRaises(ValueError):
            self.export_names()
        self.assertFalse(self.destination.exists())

    def assert_bad_fields(self, cases):
        for path, value in cases:
            with self.subTest(path=path, value=value):
                build, run = records()
                obj = {"build": build, "run": run}
                for key in path[:-1]:
                    obj = obj[key]
                if value is MISSING:
                    del obj[path[-1]]
                else:
                    obj[path[-1]] = value
                self.write_records(build, run)
                self.assert_rejected()

    def test_csv_and_launch_order(self):
        build, run = records()
        self.write_records(build, run)
        self.export_names()
        expected = ["revision,experiment,n,block,position,arm,elapsed_ms"]
        pairs = [("off,2.500000", "on,1.250000"), ("on,1.250000", "off,2.500000")] * 3
        pairs.extend([("off,2.500000", "on,2.500000"), ("on,3.000000", "off,2.500000")])
        for case in PANELS:
            for block, pair in enumerate(pairs, 1):
                for position, sample in enumerate(pair, 1):
                    expected.append(f"{build['revision']},spec-names-{case},2000000,{block},{position},{sample}")
        self.assertEqual(self.destination.read_bytes(), ("\n".join(expected) + "\n").encode())

    def test_hit_can_refuse_or_interrupt(self):
        build, run = records()
        run["panels"]["valid"]["counts"].update(refused=2, interrupts=1, active=3)
        run["panels"]["range"]["counts"].update(
            {"refused": 2, "interrupts": 1, "range-refused": 4, "generic-active": 3})
        run["panels"]["result-f64"]["counts"].update(refused=2, interrupts=1)
        self.write_records(build, run)
        self.export_names()

    def test_layouts_require_distinct_images_and_exclusive_execution(self):
        build, run = records()
        build["commands"][2][2:] = ["test-wpo-spec-names", 'ARGS=--layouts --measure "$$SPEC_RESULTS/layouts.json"']
        run["multiple"] = run["multiple_probe"] = "f" * 64
        for case, data in run["panels"].items():
            chosen = "_ordinary" if case in ("receiver", "result-array") else ""
            data["dispatch"] = {data["strip"] + suffix: [0, int(suffix == chosen), 0]
                                for suffix in ("", "_ordinary", "_alternate")}
        self.write_records(build, run)

        def layouts():
            (self.directory / "layouts.json").write_text(json.dumps(run))
            with contextlib.redirect_stdout(io.StringIO()):
                export(self.directory, self.destination, name_layouts=True)

        self.assert_rejected()
        run["multiple_probe"] = run["probe"]
        with self.assertRaises(ValueError):
            layouts()
        run["multiple_probe"] = run["multiple"]
        receiver = run["panels"]["receiver"]
        for bad in ([0, 1, 0], [1, 0, 0], [0, 0, 1], [0, False, 0]):
            receiver["dispatch"][receiver["strip"]] = bad
            with self.assertRaises(ValueError):
                layouts()
        receiver["dispatch"][receiver["strip"]] = [0, 0, 0]
        layouts()
        self.assertEqual(80, self.destination.read_text().count(",spec-name-layouts-"))

    def test_invalid_schema_identity_and_hashes(self):
        self.assert_bad_fields([
            (("build", "extra"), 0),
            (("build", "revision"), ""),
            (("build", "compiler"), "1.0.0-012345678"),
            (("build", "compiler"), False),
            (("build", "commands"), "make"),
            (("build", "commands", 2, 3), 'ARGS="wrong.json"'),
            (("build", "sha256", "libbender.a"), MISSING),
            (("build", "sha256", "bender.h"), "A" * 64),
            (("run", "panels"), []),
            (("run", "panels", "invalid"), {}),
            (("run", "panels", "range"), MISSING),
            (("run", "revision"), "b" * 40),
            (("run", "compiler"), "2.0.0-e96d7a343"),
            (("run", "sha256"), "0" * 64),
            (("run", "iterations"), 2_000_000.0),
            (("run", "fixture"), MISSING),
            (("run", "fixture"), None),
            (("run", "binaries", "on"), "short"),
            (("run", "binaries", "probe"), "0" * 64),
            (("run", "native", "wpo-off"), MISSING),
            (("run", "native", "wpo-off"), "g" * 64),
        ])

    def test_invalid_flag_controls(self):
        _, run = records()
        enabled, disabled = (run["native"][name] for name in ("enabled", "disabled"))
        self.assert_bad_fields([
            (("run", "probe"), disabled),
            (("run", "binaries", "on"), run["binaries"]["off"]),
            (("run", "native", "absent"), enabled),
            (("run", "native", "spec-off"), enabled),
            (("run", "native", "wpo-off"), enabled),
            (("run", "native", "wpo-off"), disabled),
        ])
        build, run = records()
        run["native"]["enabled"] = run["probe"] = disabled
        self.write_records(build, run)
        self.assert_rejected()

    def test_invalid_strip_names_and_counters(self):
        valid = ("run", "panels", "valid")
        result = ("run", "panels", "result-array")

        def count(panel, key):
            return ("run", "panels", panel, "counts", key)

        self.assert_bad_fields([
            (valid + ("strip",), 125),
            (("run", "panels", "range", "strip"), "nxls_nx_125_1\n"),
            (("run", "panels", "receiver", "strip"), "nxls_nx_125_2"),
            (result + ("strip",), "nxls_nx_125_1"),
            (valid + ("counts",), [0, 1, 0]),
            (count("valid", "exits"), True),
            (count("valid", "exits"), 0),
            (count("valid", "active"), 0),
            (count("valid", "active"), 2),
            (count("valid", "range-refused"), 1),
            (count("valid", "generic-active"), 1),
            (count("range", "active"), 1),
            (count("range", "range-refused"), 2),
            (count("range", "generic-active"), 0),
            (count("range", "generic-active"), 2),
            (count("receiver", "refused"), 0),
            (count("receiver", "active"), MISSING),
            (count("receiver", "active"), 1),
            (count("receiver", "range-refused"), 1),
            (count("receiver", "generic-active"), 1),
            (count("receiver", "interrupts"), 1),
            (count("receiver", "exits"), 1),
            (count("result-f64", "exits"), 0),
            (count("result-f64", "refused"), -1),
            (count("result-f64", "refused"), 0.0),
            (count("result-array", "refused"), 0),
            (count("result-array", "refused"), 2**64),
            (count("result-array", "exits"), 1),
            (count("result-array", "interrupts"), 1),
            (count("result-array", "active"), 0),
        ])
        build, run = records()
        for name in ("result-f64", "result-array"):
            run["panels"][name]["strip"] = "nxls_nx_125_3"
        self.write_records(build, run)
        self.assert_rejected()

    def test_invalid_timings(self):
        panel = ("run", "panels", "valid")
        sample = panel + ("blocks_ms", 0)
        self.assert_bad_fields([
            (panel + ("wins",), 6.0),
            (panel + ("wins",), 8),
            (panel + ("blocks_ms",), []),
            (sample, dict(on=1.25, off=2.5)),
            (sample, ["off", "on"]),
            (sample + ("off",), MISSING),
            (sample + ("extra",), 5),
            (sample + ("on",), True),
            (sample + ("on",), "1.25"),
            (sample + ("on",), 0),
            (sample + ("on",), float("nan")),
            (sample + ("on",), float("inf")),
            (sample + ("on",), 10**400),
            (panel + ("median_ms", "off"), 3),
            (panel + ("median_ms", "off"), MISSING),
        ])

    def test_duplicate_keys_at_any_depth(self):
        build, run = records()
        self.write_records(build, run)
        for name, key, duplicated in (
                ("build", '"revision":', '"revision":"", "revision":'),
                ("names", '"refused": 0', '"refused": false, "refused": 0')):
            with self.subTest(name=name):
                path = self.directory / f"{name}.json"
                original = path.read_text()
                path.write_text(original.replace(key, duplicated, 1))
                self.assert_rejected()
                path.write_text(original)

    def test_historical_forward_export(self):
        build, _ = records()
        blocks = [dict(off=2, on=1) if i % 2 == 0 else dict(on=1, off=2) for i in range(10)]
        forward = dict(revision=build["revision"], compiler=build["compiler"],
                       native_sha256=dict(off="off", on="on"), hits=400_000, misses=0,
                       wins=10, median_ms=dict(off=2, on=1), blocks_ms=blocks)
        (self.directory / "forward.json").write_text(json.dumps(forward), encoding="utf-8")
        with contextlib.redirect_stdout(io.StringIO()):
            export(self.directory, self.destination, forward=True)
        lines = self.destination.read_text().splitlines()
        self.assertEqual(len(lines), 21)
        self.assertTrue(lines[1].endswith(",lexical-forward,400000,1,1,off,2.000000"))


if __name__ == "__main__":
    unittest.main()
