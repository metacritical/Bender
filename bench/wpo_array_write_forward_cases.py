"""Offline signed PUSH2 forwarding cases, AI-authored by OpenAI GPT-6.2 Sol Fast."""

from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
import csv
import io
import json
import math
import subprocess
from unittest.mock import patch

import wpo_array_write as bench
from wpo_array_write_fixture import FORWARD_CALL, FORWARD_GATE, FORWARD_PATH


class I32ForwardCases:
    def test_i32_forward_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-i32-forward-v1")
        self.assertEqual(self.report["i32_forward_sites"],
                         {"off": 0, "on": 0, "i32-forward": 1, "off-probe": 0, "on-probe": 0, "i32-forward-probe": 1})
        expected_entry = dict.fromkeys(("off", "off-probe"), 0) | dict.fromkeys(
            ("on", "on-probe", "i32-forward", "i32-forward-probe"), 1)
        for field in ("sites", "i32_sites", "i32_exact_sites", "i32_entry_sites", "full_write_sites"):
            self.assertEqual(self.report[field], expected_entry)
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "i32-forward")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "i32-forward": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)],
                             {"i32_entry_vs_wpo": 8, "i32_forward_vs_wpo": 8, "i32_forward_vs_i32_entry": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (self.scratch / "unavailable", digest)
                                          for name, (_, digest) in bench.CANONICAL.items()}),
              redirect_stdout(io.StringIO()) as stdout):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True, shared=bench.I32_ENTRY)
            bench.main(["--i32-forward", "--verify", str(moved), "--csv", str(self.destination)])
        self.assertEqual(json.loads(stdout.getvalue())["probe_forward_hits"], self.report["probe_forward_hits"])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        control = "wpo+shared+i32+full-write+exact+entry"
        labels = ("wpo", control, f"{control}+forward", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = math.factorial(n) - int(n == 10)
            self.assertEqual(row["probe_i32_commits"], dict(zip(labels, ("0", str(hits), str(hits), "")))[arm])
            self.assertEqual(row["probe_forward_hits"], dict(zip(labels, ("0", "0", str(hits - 1), "")))[arm])
            self.assertEqual(row["i32_entry_sites"], "1" if arm in labels[1:3] else "0")
            self.assertEqual(row["i32_forward_sites"], "1" if arm == labels[2] else "0")
            self.assertEqual(row["i32_forward_wins_vs_i32_entry"], "0" if arm == labels[2] else "")
            self.assertEqual((row["load_before_1m"], row["load_after_1m"]), ("1", "1"))

    def test_i32_forward_receipts_require_only_the_forward_switch_difference(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        builds = self.report["builds"]
        candidate = builds["i32-forward"]["settings"]
        control = builds["on"]["settings"]
        self.assertEqual(candidate["BENDER_WPO_I32_FORWARD"], "1")
        self.assertEqual(
            {key: value for key, value in candidate.items()
             if key not in ("PAIR_COUNT_CC_TRACE", bench.I32_FORWARD_SWITCH)},
            {key: value for key, value in control.items() if key != "PAIR_COUNT_CC_TRACE"})
        for arm, switch, wrong in (
            ("i32-forward", bench.I32_FORWARD_SWITCH, "0"),
            ("i32-forward", bench.I32_ENTRY_SWITCH, "0"),
            ("i32-forward", bench.I32_EXACT_SWITCH, "0"),
            ("on", bench.I32_ENTRY_SWITCH, "0"),
            ("on", bench.FULL_WRITE_SWITCH, "0"),
            ("on", bench.I32_FORWARD_SWITCH, "1"),
            ("off", bench.I32_FORWARD_SWITCH, "1"),
            ("i32-forward-probe", bench.I32_FORWARD_SWITCH, "1"),
            ("c", bench.I32_FORWARD_SWITCH, "1"),
        ):
            with self.subTest(arm=arm, switch=switch):
                settings = builds[arm]["settings"]
                previous = settings.get(switch)
                settings[switch] = wrong
                self.reject("unexpected build command")
                if previous is None:
                    del settings[switch]
                else:
                    settings[switch] = previous

    def test_i32_forward_requires_separate_earlier_gate_and_original_call(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        marker = bench.I32_FORWARD_MARKER
        for arm in ("off", "on"):
            with self.subTest(arm=arm):
                _, name = bench.generated_files(arm)
                raw = (self.out / name).read_bytes()
                self.rewrite(name, raw + marker)
                self.reject("i32 forward marker count must be 0, found 1")
                self.rewrite(name, raw + FORWARD_GATE)
                self.reject("i32 entry gate count")
                self.rewrite(name, raw)

        _, name = bench.generated_files("i32-forward")
        raw = (self.out / name).read_bytes()
        for old, new, error in (
            (marker, b"", "i32 forward marker count must be 1, found 0"),
            (marker, marker * 2, "i32 forward marker count must be 1, found 2"),
            (b"L1:;", b"L4:;", "expected i32 forward PUSH2 path at an earlier PC"),
            (b"L2:;\n", b"", "expected i32 forward PUSH2 path at an earlier PC"),
            (FORWARD_GATE, b"1 /* " + FORWARD_GATE + b" */", "expected i32 forward gate and signed write call"),
            (FORWARD_GATE, FORWARD_GATE.replace(b", 2,", b", 3,"), "expected i32 forward gate and signed write call"),
            (FORWARD_GATE, FORWARD_GATE.replace(b"&nx_1_code", b"&nx_3_code"), "same writer"),
            (FORWARD_CALL, b"/* " + FORWARD_CALL + b" */", "expected i32 forward gate and signed write call"),
            (FORWARD_CALL, FORWARD_CALL.replace(b"_unboxed_1", b"_unboxed_2"), "same writer"),
            (b"if (nx_wpo_unboxed_1(x)) {}", b"", "retain the original checked call"),
        ):
            with self.subTest(old=old, new=new):
                self.assertIn(old, raw)
                self.rewrite(name, raw.replace(old, new))
                self.reject(error)
        without_forward = raw.replace(FORWARD_PATH, b"")
        self.rewrite(name, without_forward + FORWARD_PATH)
        self.reject("expected i32 forward PUSH2 path at an earlier PC")
        self.rewrite(name, raw)
        self.report["i32_forward_sites"]["i32-forward-probe"] = 0
        self.reject("i32_forward_sites: generated site count disagrees")

    def test_i32_forward_requires_separate_linked_call_in_both_images(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        for arm in ("i32-forward", "i32-forward-probe"):
            with self.subTest(arm=arm):
                name = f"{arm}.disassembly"
                raw = (self.out / name).read_bytes()
                self.rewrite(name, raw.replace(b"100000330:\tbl\t0x100000334", b"100000330:\tbl\t0x100000338"))
                self.reject("missing separate linked forward write call")
                self.rewrite(name, raw)

    def test_i32_forward_probe_rejects_missing_excess_and_unexpected_hits(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        for n in bench.SIZES:
            hits = math.factorial(n) - int(n == 10)
            name = f"check-i32-forward-probe-{n}.err"
            raw = (self.out / name).read_bytes()
            row = f"wpo-unboxed forward={hits - 1}\n".encode()
            for replacement, error in (
                (b"", "forward hits must be positive"),
                (f"wpo-unboxed forward={hits + 1}\n".encode(), "at most i32 commits"),
                (b"wpo-unboxed forward=0\n", "malformed probe stderr"),
                (b"wpo-unboxed forward=01\n", "malformed probe stderr"),
                (row * 2, "duplicate forward probe row"),
            ):
                with self.subTest(n=n, replacement=replacement):
                    self.rewrite(name, raw.replace(row, replacement))
                    self.reject(error)
            self.rewrite(name, raw)
            for arm in ("off", "on"):
                with self.subTest(n=n, arm=arm):
                    name = f"check-{arm}-probe-{n}.err"
                    raw = (self.out / name).read_bytes()
                    self.rewrite(name, raw + row)
                    self.reject("unexpected forward probe row")
                    self.rewrite(name, raw)
        self.rewrite("block-1-i32-forward-7.err", b"wpo-unboxed forward=1\n")
        self.reject("unexpected timed stderr")

    def test_i32_forward_preserves_total_signed_work(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        name = "check-i32-forward-probe-7.err"
        self.rewrite(name, (self.out / name).read_bytes().replace(b"5040", b"5039"))
        run = next(run for run in self.report["probes"] if (run["arm"], run["n"]) == ("i32-forward-probe", 7))
        run.update(write_commits=5039, length_hits=5039, i32_commits=5039)
        self.reject("shared arms must commit the same writes")

    def test_i32_forward_summary_and_receipt_must_match_probe_stderr(self):
        self.produce(i32=True, shared=bench.I32_FORWARD)
        run = next(run for run in self.report["probes"] if (run["arm"], run["n"]) == ("i32-forward-probe", 7))
        run["forward_hits"] -= 1
        self.reject("forward hits disagree with probe stderr")
        run["forward_hits"] += 1
        self.report["probe_forward_hits"]["i32-forward-probe"]["7"] -= 1
        self.reject("probe_forward_hits disagrees")

    def test_i32_forward_keeps_entry_capture_schema(self):
        self.produce(i32=True, shared=bench.I32_ENTRY)
        self.assertNotIn("i32_forward_sites", self.report)
        self.assertNotIn("probe_forward_hits", self.report)
        for probe in self.report["probes"]:
            self.assertNotIn("forward_hits", probe)
        name = "check-i32-entry-probe-7.err"
        self.rewrite(name, (self.out / name).read_bytes() + b"wpo-unboxed forward=1\n")
        self.reject("malformed probe stderr")

    def test_i32_forward_excludes_other_comparison_flags(self):
        for flag in ("--full-write", "--i32-bounds", "--i32-exact", "--i32-entry", "--regions", "--regions-f64"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--i32-forward", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)
