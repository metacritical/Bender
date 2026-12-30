"""AI-authored, deterministic fixtures for offline machine-capture verification."""

import csv
from copy import deepcopy
import json
from pathlib import Path
from statistics import median
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from wpo_machine_captures import artifact
from wpo_machine_capture_report import (
    AOT_ARMS, ARMS, CONTRASTS, FIXTURE, FORCED, ROOT, RUNTIME, SIZES, SOURCE_NAMES, SWITCHES,
    linked_arm64, orders, selection, verify,
)


ORIGINAL = Path("/recorded/tree")
OUT = Path("/recorded/capture")
CLANG = "/usr/bin/clang"
REVISION = "123456789" + "a" * 31
DISASSEMBLY = """\
0000000000000100 <_nx_42>:
     100: bl 0x200
0000000000000200 <_nx_machine_42>:
     200: bl 0x300
0000000000000300 <physical>:
     300: ldp x1, x2, [x0, #8]
     304: ldr x3, [x0, #24]
     308: mov w4, wzr
     30c: ret
"""


def fixture(directory, oracles):
    def write(name, data):
        path = directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data if isinstance(data, bytes) else data.encode())
        return {**artifact(path), "file": name}

    report = dict(
        schema=1, status="complete", authorship="AI-authored test fixture", scope="test", metric="ms",
        revision=REVISION, platform="test host", logical_cpus=2,
        compiler={**write("bender", b"synthetic compiler"), "version": f"Bender-{REVISION[:9]}"},
        cc=dict(version="test Clang", target="arm64-apple-darwin"), verify_only=False,
        env=dict(CC=CLANG, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
                 BENDER_NUM_THREADS="1", BENDER_LANES="0", BENDER_TIMESLICE="0",
                 BENDER_TOOLS=str(ORIGINAL / "tools"), XDG_CACHE_HOME=str(OUT / "cache")),
        forced_env=FORCED, arms=ARMS, runtime=deepcopy(RUNTIME),
        sources={str(name): artifact(ROOT / name) for name in SOURCE_NAMES}, builds={}, inputs={},
    )
    for label in (*ARMS, *(f"probe-{arm}" for arm in AOT_ARMS)):
        arm = label.removeprefix("probe-")
        probe = label != arm
        log = ""
        build = report["builds"][label] = dict(binary=write(label, f"synthetic {label}"), env={})
        image = str(OUT / label)
        if arm == "c":
            build["argv"] = [CLANG, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                             str(ORIGINAL / SOURCE_NAMES[1]), "-o", image]
        else:
            build["argv"] = [str(ORIGINAL / "build/bender"), "build", str(ORIGINAL / SOURCE_NAMES[0]),
                             "--production", "--no-pgo", "--no-jit", "--no-incremental", "-o", image]
            build["env"] = {f"BENDER_WPO_{key}": str(value) for key, value in zip(SWITCHES, AOT_ARMS[arm])}
            build["env"].update(BENDER_WPO_SITES=str(int(probe)), BENDER_WPO_NOTES="1")
            native = "static const uint32_t nx_42_words[] = {12,13};\n"
            if probe:
                native += "bender_native_work_event(fn->def, 0, BENDER_WORK_MACHINE_HIT);\n"
            if AOT_ARMS[arm][2]:
                native += "static int nx_machine_42(void) {\n  /* WPO machine capture guard */\n}\n"
                log += "wpo-machine-frame 42 mandel-iter return=1 polls=1 weighted=0\n"
                log += "wpo-machine-recovery 42 mandel-iter slots=1\n"
            build["linked_arm64"] = None
            if arm == "captures-arm64":
                native += r'"Lnx_arm64_42_raw:\n"' + "\n"
                log += "wpo-machine-arm64 42 mandel-iter frame=0\n"
                build["disassembly"] = write(f"{label}.disassembly", DISASSEMBLY)
                build["linked_arm64"] = linked_arm64(DISASSEMBLY, {"mandel-iter": "42"})
            build["native_c"] = write(f"{label}-native/native.c", native)
            write(f"{label}-native/native-executors.txt", "42 mandel-iter\n")
            build["plan"] = selection(directory / f"{label}-native", log, arm)
        build["log"] = write(f"{label}.log", log or "\n")

    for size, pbm in oracles.items():
        oracle = write(f"oracle-{size}.pbm", pbm)
        digest = oracle["sha256"]
        entry = report["inputs"][str(size)] = dict(
            oracle=oracle, checks=dict.fromkeys(ARMS, digest), probes={}, blocks=[])
        for arm in AOT_ARMS:
            samples = entry["probes"][arm] = {}
            capture = AOT_ARMS[arm][2]
            modes = ("normal", "forced", "helper-enabled") if capture else ("normal", "forced")
            for mode in modes:
                hits = size * size if capture and mode == "normal" else 0
                label = f"probe-{arm}-{size}-{mode}.json"
                row = dict(name="mandel-iter", source=str(ORIGINAL / SOURCE_NAMES[0]),
                           pc=0, word=12, words=2, machine_hits=hits, machine_misses=0)
                profile = dict(schema=1, deterministic={"native_entries": 1}, advisory_gc={},
                               top_native_ops=[], top_vm_exits=[])
                runtime = {} if mode == "helper-enabled" else RUNTIME[arm]
                if mode == "forced":
                    runtime = {**runtime, **FORCED}
                samples[mode] = dict(
                    work_profile=write(label, json.dumps(profile)),
                    sites=write(label + ".sites.json", json.dumps(
                        dict(schema=1, dropped=0, truncated=0, sites=[row]))),
                    entry_sites=[row] if hits else [],
                    mandel_iter_machine_hits=hits, all_machine_hits=hits,
                    runtime=runtime, stdout_sha256=digest,
                )
        for index, order in enumerate(orders(ARMS), 1):
            ms = {arm: float(index + position) for position, arm in enumerate(order)}
            entry["blocks"].append(dict(order=order, ms=ms, load_before=[0, 1, 2], load_after=[1, 2, 3],
                                        paired_ratios={f"{a}/{b}": ms[a] / ms[b] for a, b in CONTRASTS}))
        entry["median_ms"] = {arm: median(block["ms"][arm] for block in entry["blocks"]) for arm in ARMS}
        entry["median_paired_ratios"] = {
            key: median(block["paired_ratios"][key] for block in entry["blocks"])
            for key in entry["blocks"][0]["paired_ratios"]
        }
    return report


class CaptureReportTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory(prefix="wpo-machine-report-test-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.capture = self.root / "capture"
        self.csv = self.root / "samples.csv"
        self.oracles = {200: FIXTURE.read_bytes(), 1600: b"P4\n1600 1600\n" + bytes(1600 * 200)}
        reference = patch("wpo_machine_capture_report.pbm_reference", side_effect=self.oracles.__getitem__)
        reference.start()
        self.addCleanup(reference.stop)
        self.report = fixture(self.capture, self.oracles)
        self.save()

    def save(self):
        (self.capture / "results.json").write_text(json.dumps(self.report), encoding="utf-8")

    def test_directory_and_archives_export_identical_samples(self):
        rows = verify(self.capture, self.csv, compiler_path=self.capture / "bender", revision=REVISION)
        self.assertEqual(len(rows), len(SIZES) * 10 * len(ARMS))
        with self.csv.open(newline="", encoding="utf-8") as stream:
            samples = list(csv.DictReader(stream))
        physical = next(row for row in samples if row["arm"] == "captures-arm64")
        self.assertEqual((physical["s1a"], physical["arm64_linked"], physical["normal_machine_hits"],
                          physical["forced_machine_hits"], physical["helper_enabled_machine_hits"]),
                         ("0", "True", "40000", "0", "0"))
        ordinary = next(row for row in samples if row["arm"] == "wpo")
        self.assertEqual((ordinary["s1a"], ordinary["helper_enabled_machine_hits"]), ("default", ""))
        with self.assertRaises(FileExistsError):
            verify(self.capture, self.csv)
        zipped = self.root / "capture.zip"
        with ZipFile(zipped, "w") as archive:
            for path in self.capture.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(self.root))
        tarred = self.root / "capture.tgz"
        with tarfile.open(tarred, "w:gz") as archive:
            archive.add(self.capture, arcname=".")
        self.assertEqual(verify(zipped), rows)
        self.assertEqual(verify(tarred), rows)

    def test_rejects_inconsistent_receipts_before_export(self):
        def reject(record, key, value, message):
            original = record[key]
            record[key] = value
            self.save()
            with self.assertRaisesRegex(ValueError, message):
                verify(self.capture, self.csv)
            self.assertFalse(self.csv.exists())
            record[key] = original

        entry = self.report["inputs"]["1600"]
        block = entry["blocks"][0]
        reject(self.report, "status", "measuring", "complete capture")
        reject(self.report["runtime"], "wpo", RUNTIME["captures"], "S1A")
        reject(self.report["sources"][str(SOURCE_NAMES[0])], "sha256", "0" * 64, "SHA-256")
        reject(self.report["builds"]["captures"], "argv", [], "wrong build")
        reject(entry["checks"], "c", "0" * 64, "PBM hashes")
        reject(entry["probes"]["captures"]["helper-enabled"], "runtime", RUNTIME["captures"], "runtime")
        reject(entry["probes"]["captures"]["normal"], "mandel_iter_machine_hits", 0, "probe summary")
        reject(block, "order", block["order"][::-1], "balanced arm order")
        reject(block["ms"], "wpo", float("nan"), "invalid elapsed")
        reject(block["paired_ratios"], "captures/c", 9, "paired ratios")
        reject(entry["median_ms"], "captures", 99, "medians")

    def test_rechecks_linked_physical_calls_after_digest_validation(self):
        path = self.capture / "captures-arm64.disassembly"
        path.write_text(DISASSEMBLY.replace("mov w4, wzr", "mov w5, wzr"), encoding="utf-8")
        self.report["builds"]["captures-arm64"]["disassembly"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(RuntimeError, "expected one linked physical call"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_rechecks_forced_site_counters_after_digest_validation(self):
        sample = self.report["inputs"]["200"]["probes"]["captures"]["forced"]
        path = self.capture / sample["sites"]["file"]
        sites = json.loads(path.read_bytes())
        sites["sites"].append(dict(name="unrelated", machine_hits=1, machine_misses=0))
        path.write_text(json.dumps(sites), encoding="utf-8")
        sample["sites"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(ValueError, "forced deopt recorded machine hits"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())

    def test_rechecks_oracle_pbm_after_digest_validation(self):
        path = self.capture / "oracle-1600.pbm"
        path.write_bytes(self.oracles[1600][:-1] + b"\x80")
        self.report["inputs"]["1600"]["oracle"] = artifact(path)
        self.save()
        with self.assertRaisesRegex(ValueError, "PBM mismatch"):
            verify(self.capture, self.csv)
        self.assertFalse(self.csv.exists())


if __name__ == "__main__":
    unittest.main()
