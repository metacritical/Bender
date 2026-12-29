"""AI-authored replay of the guard exporter against synthetic runner output."""
import copy
import csv
import json
import unittest
from unittest.mock import patch

import test_wpo_range_guards as fixture
import wpo_guard_report as report
import wpo_range_guards as guards


class ReportTests(unittest.TestCase):
    def setUp(self):
        run = fixture.RangeGuardRunTests()
        self.addCleanup(run.doCleanups)
        run.setUp()
        self.root = run.out
        self.revision = "a" * 40
        data = json.loads(json.dumps(run.measure(verify_probes=guards.verify_decode_probes)))
        for index, arm in enumerate(fixture.ARMS):
            settings = data["builds"][arm]["settings"]
            del settings["TEST_ARM"]
            settings["BENDER_WPO_RANGE_DECODE"] = str(index)
        for row in data["samples"]:
            row["revision"] = self.revision
        with (self.root / "timings.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=report.FIELDS, lineterminator="\n")
            writer.writeheader()
            writer.writerows(data["samples"])
        self.item = data

    def export(self, item):
        data = dict(revision=self.revision, previous_emitter=self.revision, replaced_module=None,
                    compiler="1.0.0-aaaaaaaaa", workloads={"fannkuch": item})
        (self.root / "results.json").write_text(json.dumps(data))

        def git(command, *args):
            return b"tool" if command == "show" else self.revision.encode()

        with patch.object(guards, "git", git), patch.dict(guards.SIZES, {"fannkuch": (7, 10)}, clear=True):
            return report.validate(self.root, "decode")

    def test_paired_export(self):
        self.assertEqual(self.export(self.item).count(b"\n"), 25)
        for path, value in [
                (("samples", 0, "arm"), "decode"), (("samples", 1, "position"), 1),
                (("samples", 4, "elapsed_ms"), float("nan")), (("sites",), 0), (("wins",), 13),
                (("median_ms", "decode"), -1), (("builds", "shift", "integer"), "changed"),
                (("builds", "shift", "settings", "BENDER_WPO_RANGE_DECODE"), "1"),
                (("probe_checks", "counts", "10", "shift", "nxls_nx_1_2"), [0, 0, 0]),
                (("probes", "decode", "runs"), {})]:
            item = copy.deepcopy(self.item)
            target = item
            for key in path[:-1]:
                target = target[key]
            target[path[-1]] = value
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.export(item)

    def test_file_substitution(self):
        for relative in ("fannkuch/shift", "fannkuch/decode-probe", "fannkuch/shift-probe-7.log",
                         "fannkuch/decode-probe-10.log", "fannkuch/shift-native/native.c", "timings.csv"):
            path = self.root / relative
            original = path.read_bytes()
            path.write_bytes(original + b"x")
            with self.subTest(path=relative), self.assertRaises(ValueError):
                self.export(self.item)
            path.write_bytes(original)

    def test_zero_site_exclusion(self):
        data = dict(sites=0, samples=[])
        report.verify_samples(data, self.revision, "fannkuch", fixture.ARMS)
        for key, value in (("wins", 0), ("samples", self.item["samples"]), ("median_ms", {})):
            with self.assertRaises(ValueError):
                report.verify_samples({**data, key: value}, self.revision, "fannkuch", fixture.ARMS)


if __name__ == "__main__":
    unittest.main()
