"""AI-authored offline negative checks for the six-mode execution gates."""
import unittest

from wpo_jit_report import MODES, rows


class Evidence(unittest.TestCase):
    def setUp(self):
        builds = dict(vm=dict(accepted=0, records=1),
                      static=dict(accepted=0, branch_sites=0, flags=["--production", "--no-pgo"]),
                      cold=dict(accepted=0, flags=["--production"]),
                      trained=dict(accepted=1, records=1, branch_sites=2, flags=["--production"]))
        times = [{MODES[(i + j) % 6]: 1 for j in (0, 1, 5, 2, 4, 3)} for i in range(6)]
        self.work = {k: dict(native_entries=1, native_ops=5, branch_hits=int(k != "static"))
                     for k in ("static", "trained", "joint")}
        self.probes = {k: dict(entries=2, compiled=1, records=1, matches=1, seeded=2)
                       for k in (*MODES, "joint") if "+jit" in k or k == "joint"}
        self.panel = dict(args=["10"], blocks_ms=times, diagnostic_ms=dict(times[0]),
                          median_ms=dict(times[0]), work=self.work, probes=self.probes, unscored={})
        case = dict(builds=builds, joint_training=dict(records=1), panels={"sample": self.panel})
        self.report = dict(verified=True, compiler="1.0.0-aaaaaaaaa", revision="a" * 40,
                           cases={"sample": case})

    def test_no_retired_work(self):
        self.work["static"]["native_ops"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_warmup_only(self):
        self.probes["vm+jit+pgo"]["seeded"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))
        self.panel["unscored"]["vm+jit+pgo"] = "no seeded entries"
        del self.panel["median_ms"]["vm+jit+pgo"]
        samples = list(rows(self.report))
        self.assertEqual(len(samples), 36)
        self.assertEqual(sum(bool(row[8]) for row in samples), 6)

    def test_accepted_only(self):
        self.work["trained"]["branch_hits"] = 0
        with self.assertRaisesRegex(ValueError, "scoring"):
            list(rows(self.report))

    def test_separate_work_cannot_qualify_combined(self):
        for record, key in [(self.work["joint"], "native_ops"), (self.work["joint"], "branch_hits"),
                            (self.probes["joint"], "entries")]:
            old = record[key]
            record[key] = 0
            with self.assertRaisesRegex(ValueError, "scoring"):
                list(rows(self.report))
            record[key] = old


if __name__ == "__main__":
    unittest.main()
