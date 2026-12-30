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
        self.runner = run
        self.root = run.out
        self.revision = "a" * 40
        self.item = self.capture()

    def capture(self):
        data = json.loads(json.dumps(self.runner.measure(verify_probes=guards.verify_decode_probes)))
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
        return data

    def export(self, item, *, spectralnorm=False, replay_spectralnorm=None):
        data = dict(revision=self.revision, previous_emitter=self.revision, replaced_module=None,
                    compiler="1.0.0-aaaaaaaaa", workloads={self.runner.name: item})
        if spectralnorm:
            data["experiment"] = "spectralnorm"
        (self.root / "results.json").write_text(json.dumps(data))

        def git(command, *args):
            return b"tool" if command == "show" else self.revision.encode()

        with patch.object(guards, "git", git), patch.dict(guards.SIZES, {"fannkuch": (7, 10)}, clear=True):
            return report.validate(self.root, "decode", spectralnorm=(
                spectralnorm if replay_spectralnorm is None else replay_spectralnorm))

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

    def test_spectralnorm_qualified_replay_checks_sizes_load_and_outputs(self):
        self.runner.prepare_spectralnorm()
        with patch.object(guards.os, "getloadavg", return_value=(1, 2, 3), create=True):
            item = self.capture()
        verified = self.export(item, spectralnorm=True)
        self.assertEqual(verified.count(b"\n"), 25)
        self.assertTrue(all(row["n"] == "5500" for row in csv.DictReader(verified.decode().splitlines())))
        with self.assertRaisesRegex(ValueError, "wrong experiment"):
            self.export(item, spectralnorm=True, replay_spectralnorm=False)
        for path, value in [
                (("checks", "shift", "small", "stdout"), "wrong\n"),
                (("checks", "decode", "forced_small", "returncode"), 1),
                (("checks", "shift", "large", "stdout"), item["checks"]["shift"]["small"]["stdout"]),
                (("probes", "shift", "runs", "100", "stdout"), "wrong\n"),
                (("probes", "shift", "command"),
                 [arg.replace("shift.c", "unrelated.c") for arg in item["probes"]["shift"]["command"]]),
                (("timed_outputs", 1, "stderr"), "unexpected stderr\n"),
                (("timed_outputs",), []),
                (("loads",), []), (("loads", 1, "block"), 1),
                (("loads", 1, "load_after"), [1, float("inf"), 2]),
                (("samples", 0, "n"), 100)]:
            bad = copy.deepcopy(item)
            target = bad
            for key in path[:-1]:
                target = target[key]
            target[path[-1]] = value
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.export(bad, spectralnorm=True)

    def test_spectralnorm_replays_an_unscored_zero_site_capture(self):
        self.runner.prepare_spectralnorm()
        self.runner.codes = dict.fromkeys(fixture.ARMS, b"identical C without range guards")
        item = self.capture()
        self.assertEqual(self.export(item, spectralnorm=True).count(b"\n"), 1)
        with self.assertRaisesRegex(ValueError, "invalid unscored"):
            self.export({**item, "blocker": "incorrect blocker"}, spectralnorm=True)

    def test_spectralnorm_replays_probe_evidence_even_when_unscored(self):
        self.runner.prepare_spectralnorm()

        def inactive(command, **kwargs):
            result = self.runner.process(command, **kwargs)
            if str(command[0]).endswith("-probe") and command[1] == "5500":
                result.stderr = fixture.reports(0, other=5500)
            return result

        self.runner.run_process.side_effect = inactive
        item = self.capture()
        self.assertEqual(item["sites"], 2)
        self.assertIn("N=5500: no active speculation", item["blocker"])
        self.assertEqual(self.export(item, spectralnorm=True).count(b"\n"), 1)
        log = self.root / "spectralnorm/decode-probe-5500.log"
        log.write_bytes(log.read_bytes() + b"substitution\n")
        with self.assertRaisesRegex(ValueError, "build artifact changed"):
            self.export(item, spectralnorm=True)

    def test_spectralnorm_rejects_prefix_mode_before_reading_capture(self):
        with self.assertRaisesRegex(ValueError, "requires decode mode"):
            report.validate(self.root, "prefix", spectralnorm=True)


if __name__ == "__main__":
    unittest.main()
