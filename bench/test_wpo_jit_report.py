"""AI-authored offline negative checks for the six-mode execution gates."""
from contextlib import redirect_stderr
from io import StringIO
import sys
import unittest
from unittest.mock import patch

import wpo_jit_modes
from wpo_jit_report import COPY_HEADER, HEADER, LINKED_COPY_HEADER, MODES, PAIRS, rows


class Evidence(unittest.TestCase):
    def setUp(self):
        builds = dict(vm=dict(accepted=0, records=1),
                      static=dict(accepted=0, branch_sites=0, flags=["--production", "--no-pgo"]),
                      cold=dict(accepted=0, flags=["--production"]),
                      trained=dict(accepted=1, records=1, branch_sites=2, flags=["--production"]))
        times = [{MODES[(i + j) % 6]: 1 for j in (0, 1, 5, 2, 4, 3)} for i in range(6)]
        self.work = {k: dict(native_entries=1, native_ops=5, retired=1, branch_hits=int(k != "static"))
                     for k in ("static", "trained", "joint")}
        self.probes = {k: dict(entries=2, compiled=1, records=1, matches=1, seeded=2)
                       for k in (*MODES, "joint") if "+jit" in k or k == "joint"}
        self.panel = dict(args=["10"], blocks_ms=times, diagnostic_ms=dict(times[0]),
                          wins={f"{a} vs {b}": 0 for a, b in PAIRS},
                          median_ms=dict(times[0]), work=self.work, probes=self.probes, unscored={})
        self.case = dict(builds=builds, joint_training=dict(records=1), panels={"sample": self.panel})
        self.report = dict(verified=True, compiler="1.0.0-aaaaaaaaa", revision="a" * 40,
                           cases={"sample": self.case})

    def linked_capture(self):
        self.case.update(array_copy=True, linked_copy=True)
        for build, count in zip(("vm", "static", "cold", "trained"), (0, 1, 1, 2)):
            self.case["builds"][build]["linked_copy_sites"] = count
        for probe in self.probes.values():
            probe["regions"] = ["direct-copy: entries=0 iterations=0"]

    def test_legacy_capture(self):
        self.assertEqual(len(list(rows(self.report))[0]), len(HEADER))
        self.probes["joint"]["regions"] = ["direct-linked-copy: entries=1 iterations=1"]
        with self.assertRaisesRegex(ValueError, "without metadata"):
            list(rows(self.report))

    def test_no_retired_work(self):
        self.work["static"]["native_ops"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_guard_exit_after_tick(self):
        self.work["static"].update(native_entries=1, native_ops=1, retired=0)
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_invalid_native_counter(self):
        self.work["trained"]["branch_hits"] = -1
        with self.assertRaisesRegex(ValueError, "native counters"):
            list(rows(self.report))

    def test_copy_counts_require_completed_work(self):
        case = self.report["cases"]["sample"]
        case["array_copy"] = True
        for probe in self.probes.values():
            probe["regions"] = ["direct-copy: entries=0 iterations=0"]
        probe = self.probes["vm+jit"]
        probe["regions"] = ["direct-copy: entries=2 iterations=8"]
        samples = list(rows(self.report))
        self.assertEqual(samples[6][-3:], (1, 2, 8))
        case["array_copy"] = False
        with self.assertRaisesRegex(ValueError, "copy counts"):
            list(rows(self.report))
        case["array_copy"] = True
        for entries, iterations in ((2, 1), (0, 1), (3, 3), (2, 257)):
            probe["regions"] = [f"direct-copy: entries={entries} iterations={iterations}"]
            with self.assertRaisesRegex(ValueError, "copy counts"):
                list(rows(self.report))
        probe["regions"] = []
        with self.assertRaisesRegex(ValueError, "copy report"):
            list(rows(self.report))

    def test_disabled_copy_cannot_emit_diagnostics(self):
        case = self.report["cases"]["sample"]
        case["array_copy"] = False
        for probe in self.probes.values():
            probe["regions"] = []
        self.assertEqual(list(rows(self.report))[6][-3:], (0, 0, 0))
        self.report["cases"]["other"] = dict(case, array_copy=True)
        with self.assertRaisesRegex(ValueError, "mixed array copy"):
            list(rows(self.report))
        del self.report["cases"]["other"]
        self.probes["joint"]["regions"] = ["direct-copy: entries=0 iterations=0"]
        with self.assertRaisesRegex(ValueError, "copy counts"):
            list(rows(self.report))

    def test_linked_copy_requires_array_copy_before_building(self):
        stderr = StringIO()
        with (patch.object(sys, "argv", ["wpo_jit_modes.py", "--out", "unused", "--linked-copy"]),
              patch.object(wpo_jit_modes.subprocess, "check_output") as invoke, redirect_stderr(stderr),
              self.assertRaises(SystemExit) as error):
            wpo_jit_modes.main()
        self.assertEqual(error.exception.code, 2)
        self.assertIn("--linked-copy requires --array-copy", stderr.getvalue())
        invoke.assert_not_called()

    def test_count_only_emitted_site_lines(self):
        log = (b"wpo-jit-copy 4 10\nwarning: wpo-jit-copy 4 11\nwpo-jit-copy 4 12 extra\n"
               b"wpo-jit-copy 4 -1\nwpo-jit-copy 9 10")
        self.assertEqual(wpo_jit_modes.linked_copy_site_count(log), 2)

    def test_linked_copy_metadata(self):
        self.linked_capture()
        self.case["array_copy"] = False
        with self.assertRaisesRegex(ValueError, "linked copy switch"):
            list(rows(self.report))
        self.case["array_copy"] = True
        builds = self.case["builds"]
        for label, value in (("vm", 1), ("cold", -1), ("static", True)):
            with patch.dict(builds[label], linked_copy_sites=value):
                with self.assertRaisesRegex(ValueError, "site count"):
                    list(rows(self.report))
        with patch.dict(self.case, linked_copy=False):
            with self.assertRaisesRegex(ValueError, "site count"):
                list(rows(self.report))
        del builds["cold"]["linked_copy_sites"]
        with self.assertRaisesRegex(ValueError, "incomplete linked copy metadata"):
            list(rows(self.report))
        builds["cold"]["linked_copy_sites"] = 1
        del self.case["linked_copy"]
        with self.assertRaisesRegex(ValueError, "incomplete linked copy metadata"):
            list(rows(self.report))

    def test_linked_copy_requires_completed_work_in_both_probes(self):
        mode = "native+wpo+pgo+jit"
        self.linked_capture()
        ordinary = ["direct-copy: entries=2 iterations=8"]
        witness = ordinary + ["direct-linked-copy: entries=1 iterations=4"]
        self.probes[mode]["regions"] = witness
        self.probes["joint"]["regions"] = witness
        for label in (mode, "joint"):
            with self.subTest(probe=label), patch.dict(self.probes[label], regions=ordinary):
                with self.assertRaisesRegex(ValueError, "scoring"):
                    list(rows(self.report))
        self.probes["joint"]["regions"] = ordinary + ["direct-linked-copy: entries=0 iterations=0"]
        self.panel["unscored"][mode] = "no completed linked copy alongside native work"
        del self.panel["median_ms"][mode]
        del self.panel["wins"][f"{mode} vs native+wpo+pgo"]
        samples = list(rows(self.report))
        self.assertEqual(len(samples), 36)
        self.assertEqual(sum(bool(row[8]) for row in samples), 6)
        self.assertEqual(samples[-1][-11:], (1, 2, 8, 1, 2, 1, 4, 2, 8, 0, 0))

        self.probes["joint"]["regions"] = witness
        del self.panel["unscored"][mode]
        self.panel["median_ms"][mode] = 1
        self.panel["wins"][f"{mode} vs native+wpo+pgo"] = 0
        samples = list(rows(self.report))
        self.assertEqual(len(samples[0]), len(HEADER + COPY_HEADER + LINKED_COPY_HEADER))
        self.assertEqual(samples[18][-8:], (1, 1, "", "", "", "", "", ""))
        self.assertEqual(samples[-1][-8:], (1, 2, 1, 4, 2, 8, 1, 4))
        self.work["joint"]["retired"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_linked_copy_counts_are_bounded_by_each_probe(self):
        mode = "native+wpo+pgo+jit"
        self.linked_capture()
        ordinary = ["direct-copy: entries=2 iterations=8"]
        witness = ordinary + ["direct-linked-copy: entries=1 iterations=4"]
        self.probes[mode]["regions"] = witness
        self.probes["joint"]["regions"] = witness
        for label in (mode, "joint"):
            for entries, iterations in ((3, 4), (1, 9), (0, 1), (1, 0), (1, 8), (2, 7)):
                regions = ordinary + [f"direct-linked-copy: entries={entries} iterations={iterations}"]
                with self.subTest(probe=label, entries=entries, iterations=iterations):
                    with patch.dict(self.probes[label], regions=regions):
                        with self.assertRaisesRegex(ValueError, "linked copy counts"):
                            list(rows(self.report))
            regions = ["direct-copy: entries=2 iterations=130", "direct-linked-copy: entries=1 iterations=1"]
            with patch.dict(self.probes[label], regions=regions):
                with self.assertRaisesRegex(ValueError, "linked copy counts"):
                    list(rows(self.report))
        with patch.dict(self.probes["vm+jit"], regions=witness):
            with self.assertRaisesRegex(ValueError, "linked copy counts"):
                list(rows(self.report))
        with patch.dict(self.probes["joint"], regions=witness + witness[1:]):
            with self.assertRaisesRegex(ValueError, "linked copy report"):
                list(rows(self.report))

    def test_linked_copy_without_trained_sites_can_score_residual_jit(self):
        self.linked_capture()
        self.case["builds"]["trained"]["linked_copy_sites"] = 0
        self.assertEqual(list(rows(self.report))[-1][-8:], (1, 0, 0, 0, 0, 0, 0, 0))

    def test_incorrect_paired_wins(self):
        self.panel["wins"]["vm+jit vs vm"] = 1
        with self.assertRaisesRegex(ValueError, "paired wins"):
            list(rows(self.report))

    def test_joint_counters(self):
        joint = self.probes["joint"]
        for key, value in (("compiled", 0), ("seeded", 3), ("matches", 0)):
            old = joint[key]
            joint[key] = value
            with self.assertRaisesRegex(ValueError, "joint:"):
                list(rows(self.report))
            joint[key] = old

    def test_warmup_only(self):
        self.probes["vm+jit+pgo"]["seeded"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))
        self.panel["unscored"]["vm+jit+pgo"] = "no seeded entries"
        del self.panel["median_ms"]["vm+jit+pgo"]
        with self.assertRaisesRegex(ValueError, "paired wins"):
            list(rows(self.report))
        del self.panel["wins"]["vm+jit+pgo vs vm+jit"]
        samples = list(rows(self.report))
        self.assertEqual(len(samples), 36)
        self.assertEqual(sum(bool(row[8]) for row in samples), 6)

    def test_accepted_only(self):
        self.work["trained"]["branch_hits"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_separate_work_cannot_qualify_combined(self):
        self.probes["joint"]["seeded"] = 0
        for record, key in [(self.work["joint"], "native_ops"), (self.work["joint"], "branch_hits"),
                            (self.work["joint"], "retired"), (self.probes["joint"], "entries")]:
            old = record[key]
            record[key] = 0
            with self.assertRaisesRegex(ValueError, "scoring"):
                list(rows(self.report))
            record[key] = old


if __name__ == "__main__":
    unittest.main()
