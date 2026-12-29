"""AI-authored deterministic tests for the offline pair-join CSV export."""
import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
import sys
import tempfile
import unittest


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
from wpo_join_export import export


REVISION = "46cbb3031b2761e6144575f65e061a63a09a8b5c"
ORIGINAL = PurePosixPath("/original capture")
CHECKOUT = PurePosixPath("/original checkout")
SOURCE = "test/fixtures/wpo-aot-join.ben"


def aot_receipt():
    work = ORIGINAL / "aot-joins"
    build = CHECKOUT / "build"
    cli = build / "bender"
    source = CHECKOUT / SOURCE
    commands = []

    def run(*argv, **overrides):
        commands.append(dict(argv=list(map(str, argv)), overrides=overrides))

    run(cli, "--no-jit", source)
    for name in ("probe", "off", "on"):
        exe = work / name
        generated = work / (name + "-native")
        probe = name == "probe"
        run(cli, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
            *(["--native-telemetry"] if probe else []), "-c", "-o", exe,
            BENDER_WPO_PAIR_JOINS="0" if name == "off" else "1")
        argv = ["clang", "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off",
                "-UNDEBUG", "-DBENDER_AOT_NATIVE_INIT", "-I", build,
                "-I", CHECKOUT / "src/include", "-I", CHECKOUT / "src/conf"]
        if probe:
            argv += ["-I", generated, "-DJOIN_TAG=nx_10", "-DDIVIDE_TAG=nx_11"]
            unit = CHECKOUT / "test/c/wpo-aot-join-census.c"
        else:
            argv += ["-DBENDER_NATIVE_TELEMETRY=0"]
            unit = generated / "native.c"
        run(*argv, exe.with_suffix(".c"), unit, build / "libbender.a",
            "-lm", "-lpthread", "-ldl", "-framework", "Metal", "-o", exe)
        if probe:
            verify = dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
            run(exe, **verify)
            run(exe, **verify, BENDER_TIMESLICE="1", BENDER_SHARED_STACKS="1")
            run(exe, **verify, BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
            run(exe, "time")

    run(work / "off")
    run(work / "on")
    for block in range(12):
        for arm in (("on", "off") if block % 2 else ("off", "on")):
            run(work / arm, "time")

    probes = {}
    for label, counts in {
        "stock": ((6, 58, 3, 2), (4, 34, 1, 2)),
        "scheduled": ((6, 58, 3, 2), (4, 34, 1, 2)),
        "forced": ((6, 0, 0, 0), (4, 0, 0, 0)),
        "batch": ((40_000, 457_700, 19_900, 19_900), (0, 0, 0, 0)),
    }.items():
        probes[label] = {
            site: dict(zip(("entries", "native_ops", "truthy", "falsey"), row))
            for site, row in zip(("diamond", "divide-join"), counts)
        }
    return dict(commands=commands, probes=probes, sha256={}, settings=dict(
        BENDER_TOOLS=str(CHECKOUT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
        BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_PGO="1", BENDER_WPO_INCREMENTAL="0"))


def build_receipt():
    control = str(ORIGINAL / "join-control")
    return dict(revision=REVISION, compiler="1.0.0-" + REVISION[:9], pair_join_files={},
                sha256={name: hashlib.sha256(name.encode()).hexdigest()
                        for name in ("bender", "libbender.a", "bender.h")},
                commands=[
                    ["make", "NATIVE_EXECUTORS=1", "clean"],
                     ["make", "NATIVE_EXECUTORS=1", "-j6", "all"],
                     ["make", "NATIVE_EXECUTORS=1", "-k", "test-wpo-machine-c", "test-wpo-global-call",
                      "test-wpo-early-live", "test-wpo-early-tier", "test-wpo-loop-array",
                      "test-install-aot", "test-bender-doc"],
                     ["make", "NATIVE_EXECUTORS=1", "test-wpo-aot-join"],
                    ["make", "NATIVE_EXECUTORS=1", "test-wpo-aot-join",
                     'ARGS=--out "$$SPEC_RESULTS/aot-joins"'],
                    ["/usr/bin/cc", "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math",
                     "-frounding-math", "-ftrapping-math", "-Wall", "-Wextra", "-Werror",
                     "bench/wpo_join_control.c", "-o", control],
                    ["make", "-s", "NATIVE_EXECUTORS=1", "bench-wpo-join-live"],
                    [control],
                ])


class JoinExportTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.destination = self.root / "new.csv"
        self.aot = self.root / "aot-joins"

    def write_capture(self):
        build, aot = build_receipt(), aot_receipt()
        live = ["block,order,calls,checksum,vm_ms,machine_c_ms,vm_hits,vm_misses,"
                "machine_c_hits,machine_c_misses"]
        control = ["block,calls,checksum,c_ms"]
        linked = ["block,first,calls,checksum,off_ms,on_ms"]
        for block in range(12):
            standalone_order = "machine-c-first" if block % 2 else "vm-first"
            aot_first = "on" if block % 2 else "off"
            live.append(f"{block},{standalone_order},20000,200040000,2.0,1.0,0,0,19999,1")
            control.append(f"{block},20000,200040000,0.{101 + block}")
            linked.append(f"{block},{aot_first},20000,200040000,3.0,2.5")
        for directory, hashes, files in (
                (self.root, build["pair_join_files"],
                 {"wpo_join_control.c": "/* control */", "join-control": "control image",
                  "joins.csv": "\n".join(live), "control.csv": "\n".join(control)}),
                (self.aot, aot["sha256"],
                 {SOURCE: "# fixture", "probe": "probe image", "off": "off image", "on": "on image",
                  "probe-native/native.c": "/* census input */", "off-native/native.c": "/* off input */",
                  "on-native/native.c": "/* on input */", "aot.csv": "\n".join(linked)})):
            for name, data in files.items():
                path = directory / name
                path.parent.mkdir(parents=True, exist_ok=True)
                raw = (data + "\n").encode("ascii")
                path.write_bytes(raw)
                hashes[name] = hashlib.sha256(raw).hexdigest()
        self.save_receipts(build, aot)
        return build, aot

    def save_receipts(self, build, aot):
        (self.root / "build.json").write_text(json.dumps(build), encoding="ascii")
        (self.aot / "aot.json").write_text(json.dumps(aot), encoding="ascii")

    def assert_rejected(self, message):
        with self.assertRaisesRegex(ValueError, message):
            export(self.root, self.destination)
        self.assertFalse(self.destination.exists())

    def test_offline_export(self):
        self.write_capture()
        export(self.root, self.destination)
        with self.destination.open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 12)
        for block, row in enumerate(rows):
            self.assertEqual(row["revision"], REVISION)
            self.assertEqual(row["block"], str(block))
            self.assertEqual(row["standalone_order"], "machine-c-first" if block % 2 else "vm-first")
            self.assertEqual(row["aot_order"], "on" if block % 2 else "off")
            self.assertEqual(row["c_unpaired_ms"], f"0.{101 + block}")
            self.assertEqual(row["aot_on_ms"], "2.5")
            self.assertEqual(row["standalone_machine_c_hits"], "19999")
            self.assertEqual(row["aot_probe_batch_diamond_native_ops"], "457700")
            self.assertEqual(row["aot_probe_stock_divide_join_falsey"], "2")
        original = self.destination.read_bytes()
        with self.assertRaises(FileExistsError):
            export(self.root, self.destination)
        self.assertEqual(self.destination.read_bytes(), original)

    def test_every_retained_file_is_hashed(self):
        build, aot = self.write_capture()
        for directory, hashes in ((self.root, build["pair_join_files"]), (self.aot, aot["sha256"])):
            for name in hashes:
                with self.subTest(file=name):
                    path = directory / name
                    original = path.read_bytes()
                    path.write_bytes(original + b"changed\n")
                    self.assert_rejected("hash mismatch")
                    path.write_bytes(original)

    def test_bad_receipts(self):
        for message, mutate in (
                ("build revision", lambda b, a: b.update(compiler="1.0.0-d34db33f")),
                ("runtime hashes", lambda b, a: b["sha256"].pop("libbender.a")),
                ("measurement commands", lambda b, a: b["commands"].pop(3)),
                ("AOT artifact hashes", lambda b, a: a["sha256"].pop("probe")),
                ("distinct AOT", lambda b, a: a["sha256"].update(off=a["sha256"]["on"])),
                ("AOT settings", lambda b, a: a["settings"].update(BENDER_WPO_AOT_MACHINE="0")),
                ("AOT command", lambda b, a: a["commands"][1]["argv"].remove("--native-telemetry")),
                ("AOT command", lambda b, a: a["commands"][4]["overrides"].pop("BENDER_SHARED_STACKS")),
                ("AOT command", lambda b, a: a["commands"][13]["argv"].reverse()),
                ("AOT command", lambda b, a: a["commands"][13]["overrides"].update(BENDER_GC_VERIFY="1")),
                ("AOT link for off", lambda b, a: a["commands"][8]["argv"].insert(-2, "@counters.rsp")),
                ("AOT link for on", lambda b, a: a["commands"][10]["argv"].append("-DBENDER_NATIVE_RETIRE_CENSUS=1")),
                ("AOT probe counts", lambda b, a: a["probes"]["stock"]["diamond"].update(native_ops=57)),
                ("AOT probe counts", lambda b, a: a["probes"]["forced"]["diamond"].update(native_ops=11, falsey=1)),
                ("AOT probe counts", lambda b, a: a["probes"]["forced"]["diamond"].update(entries=0)),
                ("AOT probe counts", lambda b, a: a["probes"]["scheduled"]["diamond"].update(
                    truthy=0, falsey=0, native_ops=0)),
                ("AOT probe counts", lambda b, a: a["probes"]["batch"]["diamond"].update(truthy=19799, native_ops=456488)),
                ("AOT probe counts", lambda b, a: a["probes"]["batch"]["divide-join"].update(entries=1)),
                ("AOT probe counts", lambda b, a: a["probes"]["scheduled"]["diamond"].update(truthy=True))):
            with self.subTest(case=mutate):
                build, aot = self.write_capture()
                mutate(build, aot)
                # A matching binary hash must still fail the distinct-arm check.
                if message == "distinct AOT":
                    (self.aot / "off").write_bytes((self.aot / "on").read_bytes())
                self.save_receipts(build, aot)
                self.assert_rejected(message)

    def test_resealed_invalid_samples(self):
        for name, col, value, message in (
                ("joins.csv", 1, "machine-c-first", "unexpected work or order"),
                ("control.csv", 2, "200040001", "unexpected C control work"),
                ("aot.csv", 1, "on", "AOT order or work"),
                ("aot.csv", 2, "19999", "AOT order or work"),
                ("aot.csv", 3, "200040001", "AOT order or work"),
                ("aot.csv", 4, "inf", "invalid AOT timing")):
            with self.subTest(file=name, column=col):
                build, aot = self.write_capture()
                if name == "aot.csv":
                    path, hashes = self.aot / name, aot["sha256"]
                else:
                    path, hashes = self.root / name, build["pair_join_files"]
                lines = path.read_text().splitlines()
                row = lines[1].split(",")
                row[col] = value
                lines[1] = ",".join(row)
                raw = ("\n".join(lines) + "\n").encode("ascii")
                path.write_bytes(raw)
                hashes[name] = hashlib.sha256(raw).hexdigest()
                self.save_receipts(build, aot)
                self.assert_rejected(message)


if __name__ == "__main__":
    unittest.main()
