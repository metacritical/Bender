"""AI-authored offline negative checks for the six-mode execution gates."""
import unittest

from wpo_jit_report import MODES, PAIRS, rows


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
        case = dict(builds=builds, joint_training=dict(records=1), panels={"sample": self.panel})
        self.report = dict(verified=True, compiler="1.0.0-aaaaaaaaa", revision="a" * 40,
                           cases={"sample": case})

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
