"""AI-authored offline tests for same-image linked-copy attribution evidence."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
from hashlib import sha256
from io import StringIO
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import wpo_jit_modes
import wpo_linked_copy_pairs as pairs
from wpo_jit_report import MODES, PAIRS


COMBINED = "native+wpo+pgo+jit"
COPY = "direct-copy: entries=2 iterations=8"
LINKED = "direct-linked-copy: entries=1 iterations=4"


def capture(workload="mixed"):
    base = f"/capture/{workload}"
    args = ["2000000", "2", "f64", "1"] if workload == "mixed" else []
    profiles = {label: f"J1:{digit * 32}:1234." for label, digit in (("launcher", "1"), ("joint", "2"))}
    builds = dict(
        vm=dict(accepted=0, records=1, linked_copy_sites=0),
        static=dict(accepted=0, branch_sites=0, flags=["--production", "--no-pgo"], linked_copy_sites=0),
        cold=dict(accepted=0, flags=["--production"], linked_copy_sites=0),
        trained=dict(accepted=1, records=1, branch_sites=2, flags=["--production"],
                     binary="b" * 64, telemetry="c" * 64, linked_copy_sites=2,
                     profile_sha256=sha256(profiles["launcher"].encode()).hexdigest()))
    work = {label: dict(native_entries=1, native_ops=5, retired=1, branch_hits=int(label != "static"))
            for label in ("static", "trained", "joint")}
    probes = {label: dict(entries=2, compiled=1, records=1, matches=1, seeded=2, regions=[COPY],
                         **{"compile-ns": 3})
              for label in (*MODES, "joint") if "+jit" in label or label == "joint"}
    for label in (COMBINED, "joint"):
        probes[label]["regions"].append(LINKED)
    suite_blocks = [{MODES[(i + j) % 6]: 1 for j in (0, 1, 5, 2, 4, 3)} for i in range(6)]
    blocks = []
    for i, enabled_ms in enumerate((1, 3, 2, 1, 3, 1)):
        samples = {"enabled": enabled_ms, "disabled": 2}
        blocks.append({arm: samples[arm] for arm in pairs.pair_order(i)})
    independent = {
        arm: dict(launcher=deepcopy(probes[COMBINED]), joint=deepcopy(probes["joint"]), work=dict(work["joint"]))
        for arm in ("enabled", "disabled")}
    for label in ("launcher", "joint"):
        independent["disabled"][label]["regions"] = [COPY]
    diagnostic = dict(
        args=list(args), expected="d" * 64, blocks_ms=blocks, unscored="",
        median_ms={"enabled": 1.5, "disabled": 2}, wins={"enabled": 3, "disabled": 2},
        commands={"launcher": [f"{base}/trained", *args], "joint": [f"{base}/trained.probe", *args]},
        probe_env={"launcher": {"BENDER_JIT_REPORT": "1"},
                   "joint": {"BENDER_JIT_REPORT": "1",
                             "WPO_JOINT_REPORT": f"{base}/linked-pairs.{workload}.work.json"}},
        probes=independent)
    panel = dict(args=args, expected="d" * 64, blocks_ms=suite_blocks, diagnostic_ms=dict(suite_blocks[0]),
                 wins={f"{a} vs {b}": 0 for a, b in PAIRS}, median_ms=dict(suite_blocks[0]),
                 unscored={}, probes=probes, work=work, linked_pairs=diagnostic)
    env = dict(LC_ALL="C", XDG_CACHE_HOME=f"{base}/cache", BENDER_JIT="on", BENDER_NO_PROFILE="1",
               BENDER_AUTO_PGO_MIN_CALLS="1", BENDER_NUM_THREADS="1", BENDER_LANES="0",
               BENDER_PATH="/project/lib", BENDER_TOOLS="/project/tools", BENDER_JIT_LOOPS="1",
               BENDER_JIT_INDEXED="1", BENDER_JIT_VECTOR_UPDATE="1", BENDER_JIT_CAPTURE_BOUND="1",
               BENDER_JIT_ARRAY_COPY="1")
    execution = dict(cwd=base, env=env, profiles=profiles, binaries={"launcher": "b" * 64, "joint": "c" * 64},
                     stdin={"path": "/dev/null", "sha256": None})
    case = dict(array_copy=True, linked_copy=True, builds=builds, source="e" * 64, training=["20000", "2", "f64", "1"],
                joint_training=dict(records=1, profile_sha256=sha256(profiles["joint"].encode()).hexdigest()),
                linked_pair_execution=execution, panels={workload: panel})
    if workload == "k-nucleotide":
        case.update(training=[], stdin={"1000": "1" * 64, "400000": "2" * 64})
        execution["stdin"] = {"path": f"{base}/input.fa", "sha256": case["stdin"]["400000"]}
    return dict(verified=True, compiler="1.0.0-aaaaaaaaa", revision="a" * 40, cases={workload: case},
                linked_pairs=dict(verified=True, timer=pairs.TIMER, switch=pairs.SWITCH, values=dict(pairs.ARMS),
                                  options=dict(array_copy=True, linked_copy=True, linked_pairs=True,
                                               blocks=6, workloads=[workload]),
                                  command=["python3", "bench/wpo_jit_modes.py", "--out", "/capture",
                                           "--only", workload, "--array-copy", "--linked-copy", "--linked-pairs"],
                                  authorship="AI-authored diagnostic"))


class Evidence(unittest.TestCase):
    def setUp(self):
        self.report = capture()
        self.case = self.report["cases"]["mixed"]
        self.panel = self.case["panels"]["mixed"]
        self.pair = self.panel["linked_pairs"]
        self.execution = self.case["linked_pair_execution"]

    def samples(self):
        # Read back the JSON so sample order and representations match the exporter.
        return list(pairs.rows(json.loads(json.dumps(self.report))))

    def test_alternating_samples_and_evidence(self):
        samples = [dict(zip(pairs.HEADER, row, strict=True)) for row in self.samples()]
        self.assertEqual(len(samples), 12)
        self.assertEqual([sample["linked_copy"] for sample in samples[:4]], ["0", "1", "1", "0"])
        self.assertEqual([sample["paired_winner"] for sample in samples[::2]],
                         ["enabled", "disabled", "", "enabled", "disabled", "enabled"])
        self.assertEqual(samples[0]["launcher_linked_entries"], 0)
        self.assertEqual(samples[0]["joint_linked_entries"], 0)
        self.assertEqual(samples[1]["launcher_linked_entries"], 1)
        self.assertEqual(samples[1]["joint_linked_entries"], 1)
        self.assertEqual(samples[1]["elapsed_ms"], "1.000000")
        self.assertEqual(samples[1]["joint_retired"], 1)

    def test_disabled_probes_cannot_reuse_enabled_work(self):
        for label in ("launcher", "joint"):
            probe = self.pair["probes"]["disabled"][label]
            with self.subTest(probe=label), patch.dict(probe, regions=[COPY, LINKED]):
                with self.assertRaisesRegex(ValueError, "disabled .* completed linked"):
                    self.samples()
        del self.pair["probes"]["disabled"]
        with self.assertRaisesRegex(ValueError, "missing independent"):
            self.samples()

    def test_both_enabled_probes_must_show_linked_work(self):
        for label in ("launcher", "joint"):
            probe = self.pair["probes"]["enabled"][label]
            with self.subTest(probe=label), patch.dict(probe, regions=[COPY]):
                with self.assertRaisesRegex(ValueError, "scoring"):
                    self.samples()
                with patch.dict(self.pair, unscored="no completed linked copies in both enabled probes",
                                median_ms={}, wins={}):
                    rows = self.samples()
                    self.assertEqual(len(rows), 12)
                    self.assertTrue(all(row[8] and not row[9] for row in rows))

    def test_zero_sites_keep_diagnostic_samples_without_scores(self):
        self.case["builds"]["trained"]["linked_copy_sites"] = 0
        for label in (COMBINED, "joint"):
            self.panel["probes"][label]["regions"] = [COPY]
        for probe in ("launcher", "joint"):
            self.pair["probes"]["enabled"][probe]["regions"] = [COPY]
        with self.assertRaisesRegex(ValueError, "scoring"):
            self.samples()
        self.pair.update(unscored="no linked sites in the trained native image", median_ms={}, wins={})
        self.assertTrue(all(row[8] == self.pair["unscored"] and not row[9] for row in self.samples()))

    def test_joint_probe_native_work_and_feedback_must_be_independent(self):
        joint = self.pair["probes"]["disabled"]["joint"]
        with patch.dict(joint, records=2):
            with self.assertRaisesRegex(ValueError, "feedback"):
                self.samples()
        with patch.dict(self.pair["probes"]["disabled"]["work"], retired=0):
            with self.assertRaisesRegex(ValueError, "scoring"):
                self.samples()
            self.pair.update(unscored="no confirmed profile-guided native work in both joint probes",
                             median_ms={}, wins={})
            self.assertTrue(all(row[8] == self.pair["unscored"] for row in self.samples()))

    def test_reject_different_launchers_inputs_environment_or_profiles(self):
        for record, alteration, message in (
            (self.pair["commands"], {"launcher": ["/other/trained", *self.panel["args"]]}, "commands"),
            (self.pair, {"args": ["20000"]}, "held-out"),
            (self.pair, {"expected": "f" * 64}, "held-out"),
            (self.execution["stdin"], {"path": "/different"}, "stdin"),
            (self.execution["env"], {"BENDER_JIT": "off"}, "environment"),
            (self.execution["env"], {pairs.SWITCH: "0"}, "environment"),
            (self.execution["binaries"], {"launcher": "f" * 64}, "binaries"),
            (self.execution["profiles"], {"launcher": self.execution["profiles"]["joint"]}, "profile"),
            (self.pair["probe_env"], {"launcher": {}}, "probe options"),
        ):
            with self.subTest(alteration=alteration), patch.dict(record, alteration):
                with self.assertRaisesRegex(ValueError, message):
                    self.samples()

    def test_reject_incomplete_order_invalid_time_and_modified_wins(self):
        blocks = self.pair["blocks_ms"]
        for value, message in ((blocks[:-1], "blocks"), (list(reversed(blocks)), "order")):
            with patch.dict(self.pair, blocks_ms=value):
                with self.assertRaisesRegex(ValueError, message):
                    self.samples()
        for ms in (0, float("inf"), float("nan"), True):
            with self.subTest(ms=ms), patch.dict(blocks[0], enabled=ms):
                with self.assertRaisesRegex(ValueError, "timing"):
                    self.samples()
        with patch.dict(self.pair["wins"], disabled=3):
            with self.assertRaisesRegex(ValueError, "wins"):
                self.samples()

    def test_requires_validation_of_full_six_mode_report(self):
        self.panel["wins"]["vm+jit vs vm"] = 1
        with self.assertRaisesRegex(ValueError, "paired wins"):
            self.samples()

    def test_held_out_stdin_hash_matches_the_measured_fixture(self):
        report = capture("k-nucleotide")
        case = report["cases"]["k-nucleotide"]
        sample = dict(zip(pairs.HEADER, next(pairs.rows(report)), strict=True))
        self.assertEqual(sample["args"], "stdin:400000")
        self.assertEqual(sample["stdin_sha256"], case["stdin"]["400000"])
        case["linked_pair_execution"]["stdin"]["sha256"] = case["stdin"]["1000"]
        with self.assertRaisesRegex(ValueError, "stdin differs"):
            list(pairs.rows(report))

    def test_exporter_checks_before_opening_output(self):
        with (patch.object(sys, "argv", ["wpo_linked_copy_pairs.py", "report.json", "pairs.csv"]),
              patch.object(Path, "read_text", return_value=json.dumps(self.report)),
              patch.object(Path, "open") as open_output, redirect_stdout(StringIO())):
            pairs.main()
        writer = open_output.return_value.__enter__.return_value.write
        self.assertEqual(writer.call_count, 13)
        self.assertEqual(writer.call_args_list[0].args[0].strip(), ",".join(pairs.HEADER))
        self.pair["wins"]["enabled"] = 6
        with (patch.object(sys, "argv", ["wpo_linked_copy_pairs.py", "report.json", "pairs.csv"]),
              patch.object(Path, "read_text", return_value=json.dumps(self.report)),
              patch.object(Path, "open") as open_output, redirect_stderr(StringIO()),
              self.assertRaises(SystemExit)):
            pairs.main()
        open_output.assert_not_called()

    def test_bad_benchmark_options_rejected_before_building(self):
        for flags, message in (
            ([], "requires --array-copy, --linked-copy"),
            (["--array-copy"], "requires --array-copy, --linked-copy"),
            (["--linked-copy"], "requires --array-copy, --linked-copy"),
            (["--array-copy", "--linked-copy", "--blocks", "0"], "at least six blocks"),
            (["--array-copy", "--linked-copy", "--blocks", "7"], "multiple of six"),
        ):
            argv = ["wpo_jit_modes.py", "--out", "unused", "--linked-pairs", *flags]
            stderr = StringIO()
            with (self.subTest(flags=flags), patch.object(sys, "argv", argv), redirect_stderr(stderr),
                  patch.object(wpo_jit_modes.subprocess, "check_output") as invoke,
                  self.assertRaises(SystemExit) as error):
                wpo_jit_modes.main()
            self.assertEqual(error.exception.code, 2)
            self.assertIn(message, stderr.getvalue())
            invoke.assert_not_called()

    def test_paired_phase_follows_and_preserves_the_six_mode_report(self):
        argv = self.report["linked_pairs"]["command"][1:] + ["--only", "update"]
        events = []

        def measure(name, base, blocks, array_copy, linked_copy, jobs):
            events.append(("six modes", name))

            def job():
                events.append(("linked pairs", name))
                if name == "mixed":
                    raise RuntimeError("unexpected linked copies with the gate disabled")

            jobs.append((name, job))
            return {"median_ms": {COMBINED: 1}}

        git_output = ["a" * 40, "1.0.0-aaaaaaaaa", b"", "a" * 40, b""]
        with (patch.object(sys, "argv", argv), patch.object(Path, "mkdir"),
              patch.object(Path, "read_bytes", return_value=b"input"), patch.object(Path, "write_text") as write,
              patch.object(wpo_jit_modes.platform, "platform", return_value="test-platform"),
              patch.object(wpo_jit_modes, "measure", side_effect=measure),
              patch.object(wpo_jit_modes.subprocess, "check_output", side_effect=git_output),
              redirect_stdout(StringIO()), self.assertRaisesRegex(SystemExit, "linked pairs failed")):
            wpo_jit_modes.main()
        self.assertEqual(events, [
            ("six modes", "mixed"), ("six modes", "update"),
            ("linked pairs", "mixed"), ("linked pairs", "update"),
        ])
        result = json.loads(write.call_args.args[0])
        self.assertTrue(result["verified"])
        self.assertFalse(result["linked_pairs"]["verified"])
        self.assertEqual(result["cases"]["mixed"]["median_ms"], {COMBINED: 1})


if __name__ == "__main__":
    unittest.main()
