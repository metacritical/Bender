"""Offline nonallocating i32 entry test cases, AI-authored by OpenAI GPT-6.2 Sol Fast."""

from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
import csv
import io
import math
import subprocess
from unittest.mock import patch

import wpo_array_write as bench


class I32EntryCases:
    """Cases using the capture fixture in test_wpo_array_write."""

    def test_i32_entry_balanced_capture_and_offline_csv(self):
        self.produce(i32=True, shared=bench.I32_ENTRY)
        self.assertEqual(self.report["schema"], "array-write-fannkuch-i32-entry-v1")
        self.assertEqual(self.report["i32_entry_sites"],
                         {"off": 0, "on": 0, "i32-entry": 1, "off-probe": 0, "on-probe": 0, "i32-entry-probe": 1})
        self.assertEqual(self.report["i32_exact_sites"],
                         {"off": 0, "on": 1, "i32-entry": 1, "off-probe": 0, "on-probe": 1, "i32-entry-probe": 1})
        self.assertEqual(self.report["full_write_sites"], self.report["i32_exact_sites"])
        self.assertEqual(self.launches[:6], [(n, f"{arm}-probe") for n in bench.SIZES
                                             for arm in ("off", "on", "i32-entry")])
        for n in bench.SIZES:
            self.assertEqual(self.report["median_ms"][str(n)], {"off": 3, "on": 1, "i32-entry": 2, "c": 1})
            self.assertEqual(self.report["wins"][str(n)],
                             {"i32_exact_vs_wpo": 8, "i32_entry_vs_wpo": 8, "i32_entry_vs_i32_exact": 0})
        moved = self.scratch / "relocated"
        self.out.rename(moved)
        with (patch.object(subprocess, "run", side_effect=AssertionError("verification must be offline")),
              patch.object(subprocess, "check_output", side_effect=AssertionError("verification must be offline")),
              patch.dict(bench.CANONICAL, {name: (self.scratch / "unavailable", digest)
                                          for name, (_, digest) in bench.CANONICAL.items()}),
              redirect_stdout(io.StringIO())):
            with self.assertRaisesRegex(ValueError, "results.json"):
                bench.verify(moved, i32=True, shared=bench.I32_EXACT)
            bench.main(["--i32-entry", "--verify", str(moved), "--csv", str(self.destination)])
        with self.destination.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        labels = ("wpo", "wpo+shared+i32+full-write+exact", "wpo+shared+i32+full-write+exact+entry", "c")
        self.assertEqual(Counter((r["n"], r["position"], r["arm"]) for r in rows),
                         {(str(n), str(position), arm): 2 for n in bench.SIZES for position in range(1, 5)
                          for arm in labels})
        for row in rows:
            n, arm = int(row["n"]), row["arm"]
            hits = str(math.factorial(n) - int(n == 10))
            self.assertEqual(row["probe_i32_commits"], dict(zip(labels, ("0", hits, hits, "")))[arm])
            self.assertEqual(row["i32_exact_sites"], "1" if arm in labels[1:3] else "0")
            self.assertEqual(row["i32_entry_sites"], "1" if arm == labels[2] else "0")
            self.assertEqual(row["i32_entry_wins_vs_i32_exact"], "0" if arm == labels[2] else "")
            self.assertEqual((row["load_before_1m"], row["load_after_1m"]), ("1", "1"))
            self.assertNotIn("i32_bounds_sites", row)

    def test_i32_entry_receipts_require_only_the_entry_switch_difference(self):
        self.produce(i32=True, shared=bench.I32_ENTRY)
        builds = self.report["builds"]
        candidate = builds["i32-entry"]["settings"]
        control = builds["on"]["settings"]
        self.assertEqual(candidate["BENDER_WPO_I32_ENTRY"], "1")
        self.assertEqual(
            {key: value for key, value in candidate.items()
             if key not in ("PAIR_COUNT_CC_TRACE", bench.I32_ENTRY_SWITCH)},
            {key: value for key, value in control.items() if key != "PAIR_COUNT_CC_TRACE"})
        for arm, switch, wrong in (
            ("i32-entry", bench.I32_ENTRY_SWITCH, "0"),
            ("off", bench.I32_ENTRY_SWITCH, "1"),
            ("on", bench.I32_ENTRY_SWITCH, "1"),
            ("i32-entry-probe", bench.I32_ENTRY_SWITCH, "1"),
            ("c", bench.I32_ENTRY_SWITCH, "1"),
            ("off", bench.I32_EXACT_SWITCH, "1"),
            ("on", bench.I32_EXACT_SWITCH, "0"),
            ("i32-entry", bench.I32_EXACT_SWITCH, "0"),
            ("on", bench.I32_BOUNDS_SWITCH, "1"),
            ("i32-entry", bench.I32_BOUNDS_SWITCH, "1"),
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

    def test_i32_entry_marker_and_gate_are_exclusive_and_at_the_checked_call(self):
        self.produce(i32=True, shared=bench.I32_ENTRY)
        marker = b"/* WPO nonallocating i32 entry */"
        gate = b"bender_native_array_write_ok(f, nxcallee_, &d, nxargc_, sp)"
        for arm in ("off", "on", "i32-entry"):
            _, name = bench.generated_files(arm)
            raw = (self.out / name).read_bytes()
            for text, error in (
                (marker, "nonallocating i32 entry marker count"),
                (gate, "i32 entry gate count"),
                (bench.I32_BOUNDS_MARKER, "i32 induction bounds marker count"),
            ):
                with self.subTest(arm=arm, text=text):
                    self.rewrite(name, raw + text)
                    self.reject(error)
                    self.rewrite(name, raw)
            exact = bench.I32_EXACT_MARKER
            self.rewrite(name, raw.replace(exact, b"") if exact in raw else raw + exact)
            self.reject("exact i32 FP status marker count")
            self.rewrite(name, raw)

        _, name = bench.generated_files("i32-entry")
        raw = (self.out / name).read_bytes()
        self.assertIn(marker, raw)
        self.assertIn(gate, raw)
        for edited, error in (
            (raw.replace(marker, b""), "nonallocating i32 entry marker count must be 1, found 0"),
            (raw.replace(gate, b"1"), "i32 entry gate count must be 1, found 0"),
            (raw.replace(gate, gate.replace(b"(f,", b"(other,")), "i32 entry gate count"),
            (raw.replace(marker, b"") + marker, "entry marker and gate at the checked write call"),
            (raw.replace(gate, b"1") + gate, "entry marker and gate at the checked write call"),
            (raw.replace(gate, b"1 /* && " + gate + b" */"), "entry marker and gate at the checked write call"),
        ):
            with self.subTest(error=error, edited=edited):
                self.rewrite(name, edited)
                self.reject(error)
        self.rewrite(name, raw)
        self.report["i32_entry_sites"]["i32-entry-probe"] = 0
        self.reject("i32_entry_sites: generated site count disagrees")

    def test_i32_entry_requires_matching_commits_and_linked_call(self):
        self.produce(i32=True, shared=bench.I32_ENTRY)
        name = "i32-entry-probe.disassembly"
        raw = (self.out / name).read_bytes()
        self.rewrite(name, raw.replace(b"bl\t0x100000334", b"bl\t0x100000338"))
        self.reject("missing linked write call")
        self.rewrite(name, raw)
        name = "check-i32-entry-probe-7.err"
        raw = (self.out / name).read_bytes()
        self.rewrite(name, raw.replace(b"i32=5040", b"i32=5039"))
        self.reject("i32 commits must equal write commits")
        self.rewrite(name, raw.replace(b"5040", b"5039"))
        run = next(run for run in self.report["probes"] if (run["arm"], run["n"]) == ("i32-entry-probe", 7))
        run.update(write_commits=5039, length_hits=5039, i32_commits=5039)
        self.reject("shared arms must commit the same writes")

    def test_i32_entry_excludes_other_comparison_flags(self):
        for flag in ("--full-write", "--i32-bounds", "--i32-exact", "--regions", "--regions-f64"):
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                bench.main(["--i32-entry", flag, "--verify", str(self.out)])
            self.assertEqual(error.exception.code, 2)
