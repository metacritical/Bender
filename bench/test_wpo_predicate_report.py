"""AI-authored synthetic capture and tamper checks for the offline exporter."""
import csv
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from wpo_predicate_report import export


ARMS = ("native", "wpo", "machine", "trained", "machine-predicates", "trained-predicates",
        "c", "sbcl", "chez")
KERNELS = ("reduction", "midpoint", "swap")


def digest(label):
    return hashlib.sha256(label.encode()).hexdigest()


def fixture():
    timed_arms = ARMS[:6]
    report = dict(
        revision="a" * 40, platform="fixture-host", cpus=8, compiler=digest("compiler"),
        n=20000, calls=512, warmup=64, train_n=500, train_calls=64,
        options=dict(arm64=False, nan_chain=False, verify_only=False, fast=False, copies=False,
                     recovery=False, predicates=True),
        arms=list(ARMS), builds={}, probes={}, blocks=[],
        checksum={kernel: f"{index:016x}" for index, kernel in enumerate(KERNELS, 1)},
    )
    for arm in timed_arms:
        report["probes"][arm] = dict.fromkeys(KERNELS, 0 if arm in ("native", "wpo") else 576)
    for arm in (*timed_arms, "cold", "cold-predicates"):
        for label in (arm, f"probe-{arm}"):
            weight = 5 if arm.startswith("trained") else 0
            weights = {} if arm in ("native", "wpo") else dict.fromkeys(KERNELS, weight)
            build = dict(binary=digest(label), generated=digest(label + ".c"), weighted_sites=weights, bytes=1024)
            if arm.endswith("-predicates"):
                build["predicate_values"] = 3
            report["builds"][label] = build

    offsets = (0, 1, 8, 2, 7, 3, 6, 4, 5)
    for order in (offsets, offsets[::-1]):
        for shift in range(len(ARMS)):
            block = len(report["blocks"])
            report["blocks"].append(dict(
                order=[ARMS[(position + shift) % len(ARMS)] for position in order],
                ms={arm: {kernel: 1 + block + a / 4 + k / 8 for k, kernel in enumerate(KERNELS)}
                    for a, arm in enumerate(ARMS)},
                load_before=[1.5, 2.5, 3.5], load_after=[4.5, 5.5, 6.5],
            ))
    report["median_ms"] = {
        kernel: {arm: 9.5 + a / 4 + k / 8 for a, arm in enumerate(ARMS)}
        for k, kernel in enumerate(KERNELS)
    }
    return report


class PredicateReportTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="predicate-export-")
        self.addCleanup(scratch.cleanup)
        self.results = Path(scratch.name) / "results.json"
        self.destination = Path(scratch.name) / "samples.csv"

    def write_results(self, report):
        self.results.write_text(json.dumps(report), encoding="utf-8")

    def reject_tampering(self, cases):
        for path, value, message in cases:
            with self.subTest(path=path, value=value):
                report = fixture()
                target = report
                for key in path[:-1]:
                    target = target[key]
                target[path[-1]] = value
                self.write_results(report)
                with self.assertRaisesRegex(ValueError, message):
                    export(self.results, self.destination)
                self.assertFalse(self.destination.exists())

    def test_cli_exports_all_raw_samples_and_evidence(self):
        report = fixture()
        self.write_results(report)
        script = Path(__file__).with_name("wpo_predicate_report.py").resolve()
        subprocess.run([sys.executable, "-B", str(script), str(self.results), str(self.destination)],
                       cwd=self.results.parent, check=True, capture_output=True, text=True)
        with self.destination.open(newline="", encoding="utf-8") as output:
            rows = list(csv.DictReader(output))
        self.assertEqual(len(rows), 486)
        expected = ((block, position, arm, kernel, sample["ms"][arm][kernel])
                    for block, sample in enumerate(report["blocks"], 1)
                    for position, arm in enumerate(sample["order"], 1)
                    for kernel in KERNELS)
        self.assertEqual([(int(row["block"]), int(row["position"]), row["arm"], row["kernel"],
                           float(row["elapsed_ms"])) for row in rows], list(expected))
        row = next(row for row in rows if row["arm"] == "trained-predicates")
        self.assertEqual({key: row[key] for key in (
            "revision", "compiler", "n", "calls", "warmup", "train_n", "train_calls",
            "median_ms", "checksum", "machine_hits", "weighted_sites", "predicate_values",
            "binary_sha256", "generated_sha256", "binary_bytes", "probe_binary_sha256",
            "load_before_1m", "load_after_15m",
        )}, dict(
            revision="a" * 40, compiler=digest("compiler"), n="20000", calls="512", warmup="64",
            train_n="500", train_calls="64", median_ms="10.75", checksum="0000000000000001",
            machine_hits="576", weighted_sites="5", predicate_values="3",
            binary_sha256=digest("trained-predicates"), generated_sha256=digest("trained-predicates.c"),
            binary_bytes="1024", probe_binary_sha256=digest("probe-trained-predicates"),
            load_before_1m="1.5", load_after_15m="6.5",
        ))
        peer = next(row for row in rows if row["arm"] == "chez")
        for key in ("machine_hits", "weighted_sites", "predicate_values", "binary_sha256"):
            self.assertEqual(peer[key], "")

    def test_rejects_metadata_and_option_tampering(self):
        self.reject_tampering([
            (("options",), {"predicates": True}, "options"),
            (("options", "other"), False, "options"),
            (("options", "predicates"), 1, "options"),
            (("options", "verify_only"), True, "options"),
            (("options", "nan_chain"), True, "options"),
            (("revision",), "a" * 39, "revision"),
            (("compiler",), "g" * 64, "compiler"),
            (("checksum", "swap"), "A" * 16, "checksum"),
            (("cpus",), True, "cpus"),
            (("n",), 19999, "unexpected n"),
            (("calls",), 64, "calls"),
            (("warmup",), 64.0, "warmup"),
            (("train_n",), 501, "train_n"),
            (("train_calls",), 63, "train_calls"),
            (("arms",), list(ARMS[:-1]), "peer arms"),
        ])

    def test_rejects_build_and_probe_tampering(self):
        self.reject_tampering([
            (("builds",), {}, "builds"),
            (("builds", "cold", "bytes"), False, "binary size"),
            (("builds", "probe-cold-predicates", "generated"), "a" * 63, "generated SHA-256"),
            (("builds", "trained", "binary"), None, "binary SHA-256"),
            (("builds", "machine", "predicate_values"), 0, "machine: unexpected fields"),
            (("builds", "machine-predicates", "predicate_values"), 2, "invalid predicate_values"),
            (("builds", "probe-cold-predicates", "predicate_values"), 4, "predicate_values differs"),
            (("builds", "trained-predicates", "generated"), digest("trained.c"), "matches boxed"),
            (("builds", "cold", "weighted_sites", "swap"), 1, "invalid weighted_sites"),
            (("builds", "trained", "weighted_sites", "midpoint"), 0, "invalid weighted_sites"),
            (("builds", "trained", "weighted_sites", "swap"), 6, "weighted_sites differs"),
            (("probes", "machine-predicates", "swap"), 575, "576 machine hits"),
            (("probes", "native", "reduction"), False, "0 machine hits"),
            (("probes", "c"), dict.fromkeys(KERNELS, 0), "probes"),
        ])

    def test_rejects_timing_and_load_tampering(self):
        self.reject_tampering([
            (("blocks",), fixture()["blocks"][:-1], "18 timing blocks"),
            (("blocks", 0, "order"), fixture()["blocks"][1]["order"], "arm order"),
            (("blocks", 0, "load_before"), [1, 2], "load_before"),
            (("blocks", 0, "load_after", 2), -1, "load_after"),
            (("blocks", 0, "load_after", 2), float("inf"), "load_after"),
            (("blocks", 0, "ms"), {}, "timings"),
            *((("blocks", 0, "ms", "chez", "swap"), bad, "invalid elapsed ms")
              for bad in (0, -1, True, "1.0", float("nan"), float("inf"))),
            (("median_ms", "swap", "chez"), 1.0, "invalid median_ms"),
        ])

    def test_rejects_matching_tampering_in_probe_and_timed_builds(self):
        report = fixture()
        for label in ("trained", "probe-trained"):
            report["builds"][label]["weighted_sites"]["swap"] += 1
        self.write_results(report)
        with self.assertRaisesRegex(ValueError, "weighted_sites differ between boxed and predicate builds"):
            export(self.results, self.destination)
        report = fixture()
        for label in ("cold-predicates", "probe-cold-predicates"):
            report["builds"][label]["predicate_values"] += 1
        self.write_results(report)
        with self.assertRaisesRegex(ValueError, "untrained predicate builds: predicate_values differ"):
            export(self.results, self.destination)
        self.assertFalse(self.destination.exists())

    def test_rejects_duplicate_json_keys(self):
        data = json.dumps(fixture())
        self.results.write_text(data.replace('"predicates": true', '"predicates": false, "predicates": true'),
                                encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate JSON key: predicates"):
            export(self.results, self.destination)
        self.assertFalse(self.destination.exists())


if __name__ == "__main__":
    unittest.main()
