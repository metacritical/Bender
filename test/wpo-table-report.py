"""Exercise WPO table-hit report verification with synthetic offline captures.

AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile, ZipInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
import wpo_table_hit as runner
from wpo_table_report import CSV_HEADER, verify


ORIGINAL = PurePosixPath("/original archive/capture")
SOURCE_TREE = PurePosixPath("/original source/checkout")
CLI = str(SOURCE_TREE / "build/bender")
CC = "/original toolchain/bin/cc"
REVISION = "50e96753a5c8cd7845d1e643de22d6fa1ef7ab31"
REGISTRATION = b"native_init: registered 4 wrappers\n"


def receipt(original, data):
    return dict(path=str(original), sha256=hashlib.sha256(data).hexdigest())


def artifact(directory, name, data):
    path = directory / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return receipt(ORIGINAL / name, data)


def source(path):
    return receipt(SOURCE_TREE / path.relative_to(runner.ROOT).as_posix(), path.read_bytes())


def build(directory, stage, path, arm, probe=False):
    name = f"{stage}/{arm}"
    if arm == "c":
        argv = [CC, *runner.C_FLAGS, source(path)["path"], "-o", "c", "-lm"]
        details = dict(header=source(path.with_name("input.h")))
        settings = {}
    else:
        variant = "hit" if arm == "hit-probe" else arm
        argv = [CLI, "--aot", source(path)["path"], *runner.AOT_FLAGS, "-o", arm]
        if probe:
            argv += ["--ldflags", runner.PROBE_FLAG]
        settings = runner.build_settings(variant)
        hits = int(variant == "hit")
        reuse = int(variant != "ordinary")
        details = dict(native=artifact(directory, f"{name}-native/native.c",
                                       b"int wrappers;\n" + runner.MARKER * hits + runner.REUSE_MARKER * reuse),
                       launcher=artifact(directory, f"{name}.c", b"int main(void) { return 0; }\n"),
                       hit_sites=hits, reuse_sites=reuse)
    return dict(argv=argv, settings=settings, source=source(path), **details,
                log=artifact(directory, f"{name}.build.log", b"compiled\n"),
                binary=artifact(directory, name, f"synthetic image for {name}\n".encode()))


def launch(directory, name, argv, expected, *, native=False, counts=None, **extra):
    stderr = REGISTRATION if native else b""
    if counts is not None:
        stderr += b"".join(f"wpo-table-hit commits={n}\n".encode() for n in counts)
        extra.update(commits=sum(counts), commits_per_site=counts)
    return dict(argv=argv, exit=0, stdout=artifact(directory, f"{name}.out", expected),
                stderr=artifact(directory, f"{name}.err", stderr), **extra)


def write_capture(directory, runtime_dir):
    toolchain = {}
    runtime_dir.mkdir()
    for name in ("bender", "bender.h", "libbender.a"):
        data = f"synthetic runtime artifact: {name}\n".encode()
        (runtime_dir / name).write_bytes(data)
        toolchain[name] = receipt(SOURCE_TREE / "build" / name, data)
    environment = dict(LC_ALL="C", CC=CC, BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
                       BENDER_PATH=str(SOURCE_TREE / "lib"), BENDER_TOOLS=str(SOURCE_TREE / "tools"),
                       XDG_CACHE_HOME=str(ORIGINAL / "cache"))
    regression = dict(builds={arm: build(directory, "regression", runner.FIXTURE, arm, probe=True)
                              for arm in ("reuse", "hit")},
                      force_deopt=runner.FORCED, gc_verification=runner.VERIFY_GC, results={})
    for mode, (minimum, _) in runner.FIXTURE_HITS.items():
        results = regression["results"][mode] = {}
        for arm in ("vm", "reuse", "hit", "forced"):
            binary = "hit" if arm == "forced" else arm
            argv = [CLI, "--no-jit", source(runner.FIXTURE)["path"]] if arm == "vm" else [f"./{binary}"]
            counts = ([minimum] if minimum and arm == "hit" else []) if binary == "hit" else None
            results[arm] = launch(directory, f"regression/{arm}-{mode}", [*argv, mode], f"{mode} ok\n".encode(),
                                  native=arm != "vm", counts=counts)
    inputs = {1000: artifact(directory, "k-nucleotide/input.1000.fa",
                             (runner.GAME / "expected/input.1000.fa").read_bytes())}
    large = directory / "k-nucleotide/input.400000.fa"
    inputs[400000] = dict(path=str(ORIGINAL / "k-nucleotide/input.400000.fa"),
                          sha256=runner.write_verified_stdin(large))
    builds = {arm: build(directory, "k-nucleotide", runner.C_SOURCE if arm == "c" else runner.SOURCE,
                         arm, probe=arm == "hit-probe") for arm in (*runner.ARMS, "hit-probe")}
    expected = {n: path.read_bytes() for n, path in runner.EXPECTED.items()}

    def sample(phase, n, arm, counts=None, **extra):
        argv = [CLI, "--no-jit", source(runner.SOURCE)["path"]] if arm == "vm" else [f"./{arm}"]
        return launch(directory, f"k-nucleotide/{phase}-{arm}-{n}", argv, expected[n],
                      counts=counts, native=arm not in ("vm", "c"), n=n, arm=arm, **extra)

    blocks = []
    for index, order in enumerate(runner.block_orders(), 1):
        runs = [sample(f"block-{index}", n, arm, process_ms=float(n + index + runner.ARMS.index(arm)))
                for n, arm in order]
        blocks.append(dict(runs=runs, load_before=[1.5, 1.7, 2.1], load_after=[1.4, 1.6, 2.0]))
    panel = dict(
        inputs=inputs, expected={n: source(path) for n, path in runner.EXPECTED.items()},
        update_limits={n: sum(5 * n - width + 1 for width in runner.WIDTHS) for n in runner.SIZES},
        builds=builds, blocks=blocks, summary=runner.summarize(blocks),
        oracles={n: sample("oracle", n, "vm") for n in runner.SIZES},
        probes={n: sample("check", n, "hit-probe", [5]) for n in runner.SIZES},
        forced=sample("forced", 1000, "hit-probe", []),
        checks=[sample("check", n, arm) for n in runner.SIZES for arm in runner.ARMS],
    )
    report = dict(authorship="Synthetic evidence, AI-authored by OpenAI GPT-6.2 Sol Fast", revision=REVISION,
                  bender=f"1.0.0-{REVISION[:9]}", platform="test-platform", c_compiler="test compiler",
                  environment=environment, toolchain=toolchain, force_deopt=runner.FORCED,
                  regression=regression, benchmark=panel)
    (directory / "results.json").write_text(json.dumps(report), encoding="utf-8")


class TableReportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.template = Path(temporary.name) / "raw"
        cls.runtime_dir = Path(temporary.name) / "retained runtime"
        write_capture(cls.template, cls.runtime_dir)

    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.capture = self.root / "moved capture"
        shutil.copytree(self.template, self.capture)
        self.result = self.capture / "results.json"
        self.report = json.loads(self.result.read_text(encoding="utf-8"))
        self.panel = self.report["benchmark"]
        self.destination = self.root / "table.csv"

    def save(self):
        self.result.write_text(json.dumps(self.report), encoding="utf-8")

    def reject(self, message):
        self.save()
        with self.assertRaisesRegex(ValueError, message):
            verify(self.capture, self.destination)
        self.assertFalse(self.destination.exists())

    def archive(self, prefix="", extras=None):
        path = self.root / "table.zip"
        with ZipFile(path, "w") as archive:
            for file in self.capture.rglob("*"):
                if file.is_file():
                    archive.write(file, prefix + file.relative_to(self.capture).as_posix())
            for name, value in (extras or {}).items():
                archive.writestr(name, value)
        return path

    def test_moved_capture_exports_all_64_launches(self):
        verify(self.capture, self.destination, runtime_dir=self.runtime_dir, revision=REVISION)
        with self.destination.open(newline="", encoding="utf-8") as stream:
            reader = csv.DictReader(stream)
            self.assertEqual(reader.fieldnames, list(CSV_HEADER))
            rows = list(reader)
        self.assertEqual(len(rows), 64)
        expected_order = [(str(i), str(j), str(n), arm)
                          for i, order in enumerate(runner.block_orders(), 1)
                          for j, (n, arm) in enumerate(order, 1)]
        self.assertEqual([(r["block"], r["position"], r["n"], r["arm"]) for r in rows], expected_order)
        for row in rows:
            arm, n = row["arm"], row["n"]
            run = self.panel["blocks"][int(row["block"]) - 1]["runs"][int(row["position"]) - 1]
            self.assertEqual(float(row["process_ms"]), run["process_ms"])
            self.assertEqual(row["stdout_sha256"], run["stdout"]["sha256"])
            self.assertEqual(row["binary_sha256"], self.panel["builds"][arm]["binary"]["sha256"])
            self.assertEqual(row["input_sha256"], self.panel["inputs"][n]["sha256"])
            self.assertEqual(row["probe_commits"], "5" if arm == "hit" else "")
        with self.assertRaises(FileExistsError):
            verify(self.capture, self.destination)

    def test_wrapped_zip_matches_flat_archive_and_moved_directory(self):
        rows = verify(self.capture)
        for prefix in ("", "capture snapshot/"):
            with self.subTest(prefix=prefix):
                self.assertEqual(verify(self.archive(prefix)), rows)

    def test_untimed_modes_require_explicit_selection(self):
        self.panel.update(blocks=[], summary={})
        self.reject("expected 8 timing blocks")
        self.assertEqual(verify(self.capture, mode="verify-only"), [])
        with self.assertRaisesRegex(ValueError, "CSV requires a timed capture"):
            verify(self.capture, self.destination, mode="verify-only")
        del self.report["benchmark"]
        self.report["bender"] = "1.0.0"
        self.reject("results.json: unexpected fields")
        self.assertEqual(verify(self.capture, mode="regression-only"), [])

    def test_changed_canonical_input_with_updated_fingerprint(self):
        name = "k-nucleotide/input.400000.fa"
        self.panel["inputs"]["400000"] = artifact(self.capture, name, b">THREE changed\nACGT\n")
        self.reject("canonical FASTA")

    def test_changed_small_input_with_updated_fingerprint(self):
        name = "k-nucleotide/input.1000.fa"
        self.panel["inputs"]["1000"] = artifact(self.capture, name, b">THREE changed\nACGT\n")
        self.reject("noncanonical FASTA")

    def test_wrong_stdout_with_updated_fingerprint(self):
        run = self.panel["oracles"]["1000"]
        run["stdout"] = artifact(self.capture, "k-nucleotide/oracle-vm-1000.out", b"looks plausible\n")
        self.reject("wrong stdout")

    def test_wrong_expected_receipt(self):
        self.panel["expected"]["1000"]["sha256"] = "0" * 64
        self.reject("knucleotide.1000.out: SHA-256 mismatch")

    def test_changed_artifact(self):
        (self.capture / "k-nucleotide/c.build.log").write_bytes(b"modified log")
        self.reject("c.build.log: SHA-256 mismatch")

    def test_missing_artifact(self):
        (self.capture / "k-nucleotide/ordinary").unlink()
        self.reject("ordinary: missing artifact")

    def test_recorded_path_cannot_replace_local_member(self):
        self.panel["inputs"]["1000"]["path"] = str(self.capture / "k-nucleotide/input.1000.fa")
        self.reject("wrong recorded path")

    def test_symlinked_directory_is_rejected(self):
        shutil.move(self.capture / "regression", self.root / "outside")
        (self.capture / "regression").symlink_to(self.root / "outside", target_is_directory=True)
        self.reject("symlink in artifact path")

    def test_traversal_zip_entry_is_rejected(self):
        for name in ("../outside", "/absolute", "root\\outside"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "unsafe or duplicate ZIP member"):
                verify(self.archive(extras={name: b"extra"}))

    def test_zip_symlink_is_rejected(self):
        link = ZipInfo("extra")
        link.create_system = 3
        link.external_attr = 0o120777 << 16
        with self.assertRaisesRegex(ValueError, "unsafe or duplicate ZIP member"):
            verify(self.archive(extras={link: b"../../outside"}))

    def test_duplicate_json_key_is_rejected(self):
        self.result.write_text('{"benchmark": {}, "benchmark": {}}', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate JSON key"):
            verify(self.capture, self.destination)
        self.assertFalse(self.destination.exists())

    def test_wrong_markers_with_updated_fingerprint_and_counts(self):
        build = self.panel["builds"]["hit"]
        name = "k-nucleotide/hit-native/native.c"
        build["native"] = artifact(self.capture, name, b"int native_source;\n")
        build["hit_sites"] = build["reuse_sites"] = 0
        self.reject("table-hit markers")

    def test_missing_reuse_marker_in_control(self):
        build = self.panel["builds"]["reuse"]
        build["native"] = artifact(self.capture, "k-nucleotide/reuse-native/native.c", b"int wrappers;\n")
        build["reuse_sites"] = 0
        self.reject("unexpected table-reuse emission")

    def test_probe_launcher_must_match_timed_hit(self):
        probe = self.panel["builds"]["hit-probe"]
        probe["launcher"] = artifact(self.capture, "k-nucleotide/hit-probe.c", b"int launcher;\n")
        self.reject("different generated C")

    def test_probe_binary_must_differ_from_timed_hit(self):
        probe = self.panel["builds"]["hit-probe"]
        probe["binary"] = artifact(self.capture, "k-nucleotide/hit-probe",
                                   (self.capture / "k-nucleotide/hit").read_bytes())
        self.reject("expected distinct binaries")

    def test_probe_flag_must_be_absent_from_timed_build(self):
        self.panel["builds"]["hit"]["argv"].extend(("--ldflags", runner.PROBE_FLAG))
        self.reject("wrong build argv or settings")

    def test_missing_probe_receipt(self):
        del self.panel["probes"]["400000"]
        self.reject("k-nucleotide/probes: unexpected fields")

    def test_probe_receipt_disagrees_with_stderr(self):
        self.panel["probes"]["1000"].update(commits=2, commits_per_site=[2])
        self.reject("commit counts disagree with stderr")

    def test_probe_stderr_exceeds_update_limit(self):
        value = self.panel["update_limits"]["1000"] + 1
        probe = self.panel["probes"]["1000"]
        probe.update(commits=value, commits_per_site=[value], stderr=artifact(
            self.capture, "k-nucleotide/check-hit-probe-1000.err",
            REGISTRATION + f"wpo-table-hit commits={value}\n".encode()))
        self.reject("invalid commit counts")

    def test_forced_benchmark_probe_must_not_commit(self):
        self.panel["forced"].update(commits=1, commits_per_site=[1], stderr=artifact(
            self.capture, "k-nucleotide/forced-hit-probe-1000.err", REGISTRATION + b"wpo-table-hit commits=1\n"))
        self.reject("forced-hit-probe-1000: invalid commit counts")

    def test_force_deopt_receipts_are_required(self):
        self.report["regression"]["force_deopt"] = {}
        self.reject("wrong force-deopt or GC verification")
        self.report["force_deopt"] = {}
        self.reject("wrong force-deopt settings")

    def test_missing_regression_mode(self):
        del self.report["regression"]["results"]["callback"]
        self.reject("regression/results: unexpected fields")

    def test_c_control_cannot_emit_native_registration(self):
        run = self.panel["checks"][3]
        run["stderr"] = artifact(self.capture, "k-nucleotide/check-c-1000.err", REGISTRATION)
        self.reject("unexpected stderr")

    def test_load_and_time_must_be_finite(self):
        block = self.panel["blocks"][0]
        block["load_before"][0] = float("nan")
        self.reject("invalid load_before")
        block["load_before"][0] = 0
        block["runs"][0]["process_ms"] = float("inf")
        self.reject("invalid process_ms")

    def test_full_order_is_required(self):
        block = self.panel["blocks"][1]
        block["runs"][0], block["runs"][1] = block["runs"][1], block["runs"][0]
        self.reject("launch order or identity")
        block["runs"].pop()
        self.reject("incomplete launch order")

    def test_summary_is_recomputed(self):
        self.panel["summary"]["400000"]["comparisons"]["hit_vs_reuse"]["wins"] += 1
        self.reject("incorrect timing summary")

    def test_exit_status_must_be_integer_zero(self):
        self.panel["blocks"][0]["runs"][0]["exit"] = False
        self.reject("launch argv or exit status")

    def test_retained_runtime_is_rehashed_when_supplied(self):
        runtime = self.root / "runtime"
        shutil.copytree(self.runtime_dir, runtime)
        (runtime / "libbender.a").write_bytes(b"changed runtime")
        with self.assertRaisesRegex(ValueError, "libbender.a: SHA-256 mismatch"):
            verify(self.capture, self.destination, runtime_dir=runtime)
        self.assertFalse(self.destination.exists())


if __name__ == "__main__":
    unittest.main()
