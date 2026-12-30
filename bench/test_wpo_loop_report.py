"""AI-authored offline regression cases by OpenAI GPT-6.2 Sol Fast."""

from copy import deepcopy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_loop_report as report


class SiteTotalsTest(unittest.TestCase):
    def setUp(self):
        self.source = "/capture/bench/fannkuch.ben"
        self.plan = [
            {"name": "core", "pc": 3, "resume": 5},
            {"name": "core", "pc": 8, "resume": 11},
        ]
        self.profile = {
            "schema": 1, "dropped": 0, "truncated": 0,
            "sites": [
                {"name": "core", "source": self.source, "pc": 3, "span_hits": 5, "span_misses": 2},
                {"name": "core", "source": self.source, "pc": 8, "span_hits": 3, "span_misses": 0},
                {"name": "boot", "source": "boot.ben", "pc": 0, "span_hits": 0, "span_misses": 0},
            ],
        }

    def test_successful_widths_and_misses(self):
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, False),
                         {"core": {"hits": 8, "misses": 2, "arithmetic": 19}})

    def test_unreached_is_distinct_from_forced_miss(self):
        for site in self.profile["sites"]:
            site["span_hits"] = 0
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, True),
                         {"core": {"hits": 0, "misses": 2, "arithmetic": 0}})
        self.profile["sites"][0]["span_misses"] = 0
        self.assertEqual(report.site_totals(self.profile, self.plan, self.source, False), {})

    def test_forced_hits_and_incomplete_profiles_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "forced-deoptimization"):
            report.site_totals(self.profile, self.plan, self.source, True)
        for field in ("dropped", "truncated"):
            with self.subTest(field=field):
                profile = {**self.profile, field: 1}
                with self.assertRaisesRegex(ValueError, "incomplete"):
                    report.site_totals(profile, self.plan, self.source, False)

    def test_duplicate_unplanned_and_wrong_source_counters_are_rejected(self):
        hit = self.profile["sites"][0]
        for row in (hit, {**hit, "pc": 77}, {**hit, "source": "boot.ben", "pc": 8}):
            with self.subTest(row=row):
                profile = {**self.profile, "sites": [*self.profile["sites"], row]}
                with self.assertRaisesRegex(ValueError, "unexpected span counter site"):
                    report.site_totals(profile, self.plan, self.source, False)


class StripProfileTest(unittest.TestCase):
    SOURCE = "/capture/nbody.ben"
    WORD = 0x10000 | report.OPCODES.index("JOP_ADD")

    def setUp(self):
        self.plan = ({"advance": ("3", (0, self.WORD, self.WORD)),
                      "offset-momentum": ("2", (0, self.WORD, self.WORD))},
                     {("3", 1): "guarded", ("3", 2): "guarded", ("2", 1): "guarded"})
        self.site = {"name": "advance", "source": self.SOURCE, "pc": 1, "word": self.WORD,
                     "words": 3, "op": "JOP_ADD", "strip_ops": 1, "span_hits": 0, "span_misses": 0,
                     "helper_ops": 0, "helper_returns": 0}

    def profile(self, *sites):
        return {"schema": 1, "dropped": 0, "truncated": 0, "sites": list(sites)}

    def test_log_and_markers_allow_repeated_emission_for_the_same_pc(self):
        log = (b"def 3 advance arity 1 slots 1 instrs 3\n"
               b"wpo-local-strip 3 advance header=0 pc=1 resume=2 inputs=guarded ssa=(7)\n"
               b"wpo-local-strip 3 advance header=0 pc=1 resume=2 inputs=guarded ssa=(7)\n")
        code = (f"static const uint32_t nx_3_words[] = {{0,{self.WORD},{self.WORD}}};\n".encode()
                + b"/* checked machine strip at 1 */\n/* WPO local strip arithmetic */\n" * 2)
        plans = [["3", "advance", "0", "1", "2", "guarded", "(7)"]] * 2
        self.assertEqual(report.strip_plan(log, code, plans, 2, "fixture"),
                         ({"advance": self.plan[0]["advance"]}, {("3", 1): "guarded"}))
        with self.assertRaisesRegex(ValueError, "strip plan differs"):
            report.strip_plan(log, code.replace(b"at 1", b"at 2", 1), plans, 2, "fixture")
        with self.assertRaisesRegex(ValueError, "ambiguous build definition"):
            report.strip_plan(log + b"def 4 advance arity 1 slots 1 instrs 3\n",
                              code, plans, 2, "fixture")

    def test_counter_binds_to_source_definition_word_and_opcode(self):
        totals, sites = report.strip_totals(self.profile(self.site), self.plan, self.SOURCE, "check")
        self.assertEqual(totals, {"advance": {"arithmetic": 1, "guarded": 1}})
        self.assertEqual(sites, {("3", 1): 1})
        for corrupt in ({"source": "other.ben"}, {"name": "other"}, {"word": self.WORD + 256},
                        {"words": 4}, {"pc": 0}, {"pc": True}, {"op": "JOP_MULTIPLY"}):
            with self.subTest(corrupt=corrupt), self.assertRaisesRegex(ValueError, "unmatched"):
                report.strip_totals(self.profile({**self.site, **corrupt}), self.plan, self.SOURCE, "check")
        with self.assertRaisesRegex(ValueError, "duplicate"):
            report.strip_totals(self.profile(self.site, self.site), self.plan, self.SOURCE, "check")

    def test_incomplete_profiles_and_boxed_span_counters_are_rejected(self):
        for field in ("dropped", "truncated"):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "incomplete"):
                report.strip_totals({**self.profile(self.site), field: 1}, self.plan, self.SOURCE, "check")
        for field in ("span_hits", "span_misses", "helper_ops", "helper_returns"):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "span or helper"):
                report.strip_totals(self.profile({**self.site, field: 1}), self.plan, self.SOURCE, "check")

    def test_large_execution_and_forced_residuals_are_verified(self):
        path = "apps/nbody"
        labels = ("probe", "probe-forced", "probe-large")
        profiles, receipts = {}, {}
        for label, advance in zip(labels, (290000, 30000, 87000000)):
            prefix = f"{path}/{label}.json"
            profiles[prefix] = {"schema": 1}
            profiles[prefix + ".sites.json"] = self.profile(
                {**self.site, "strip_ops": advance},
                {**self.site, "strip_ops": 30, "name": "offset-momentum"},
            )
            receipts[label] = {name: {"arithmetic": count, "guarded": count}
                               for name, count in (("advance", advance), ("offset-momentum", 30))}
        result = {"builds": {"probe": {"argv": ["bender", "--aot", self.SOURCE]}},
                  "probes": receipts, "executed": True}

        def read(name):
            return json.dumps(profiles[name]).encode()

        report.verify_strip_probes(read, path, "nbody", result, self.plan)
        forced = profiles[f"{path}/probe-forced.json.sites.json"]["sites"][0]
        forced["pc"] = 2  # Same total and a planned PC, but never executed at check size.
        with self.assertRaisesRegex(ValueError, "unexpected residual strip sites"):
            report.verify_strip_probes(read, path, "nbody", result, self.plan)
        forced["pc"] = 1
        profiles[f"{path}/probe-large.json.sites.json"]["sites"][0]["strip_ops"] = 290000
        receipts["probe-large"] = receipts["probe"]
        with self.assertRaisesRegex(ValueError, "unexpected strip execution"):
            report.verify_strip_probes(read, path, "nbody", result, self.plan)


class StripDisassemblyTest(unittest.TestCase):
    TEXT = b"""
apps/nbody/loops:\tfile format mach-o arm64
Disassembly of section __TEXT,__text:
0000000100000000 <_nxls_nx_3_2>:
100000000:\tadd x0, x0, x1
100000004:\tret
0000000100000008 <_main>:
100000008:\tret
000000010000000c <_nxls_nx_3_2_c>:
10000000c:\tret
Disassembly of section __TEXT,__stubs:
100000010:\tret
"""

    def test_counts_only_linked_strip_symbols(self):
        self.assertEqual(report.linked_strip_counts(self.TEXT, "loops"),
                         {b"_nxls_nx_3_2": 2, b"_nxls_nx_3_2_c": 1})
        with self.assertRaisesRegex(ValueError, "unexpected linked disassembly"):
            report.linked_strip_counts(self.TEXT, "wpo")
        with self.assertRaisesRegex(ValueError, "duplicate strip symbol"):
            report.linked_strip_counts(self.TEXT.replace(b"_3_2_c", b"_3_2"), "loops")


class TimingRowsTest(unittest.TestCase):
    ARMS = ("native", "wpo", "loops", "c")

    def setUp(self):
        self.values = {"native": 10.0, "wpo": 5.0, "loops": 6.0, "c": 2.0}
        orders = (
            ("native", "c", "wpo", "loops"),
            ("wpo", "native", "loops", "c"),
            ("loops", "wpo", "c", "native"),
            ("c", "loops", "native", "wpo"),
        )
        self.result = {
            "inputs": ["7", "9"], "builds": {},
            "warm": {arm: 200.0 for arm in self.ARMS},
            "blocks": [{"ms": {arm: self.values[arm] for arm in order}, "load": [2.5, 3]}
                       for order in orders],
            "median_ms": self.values.copy(), "wins": 0,
        }

    def rows(self, result):
        return [dict(zip(report.CSV_HEADER, row)) for row in
                report.timing_rows("fannkuch", result, self.ARMS, "stdout-hash")]

    def test_samples_keep_order_phase_and_elapsed_values(self):
        rows = self.rows(self.result)
        self.assertEqual(len(rows), 20)
        self.assertEqual([r["arm"] for r in rows[:4]], list(self.ARMS))
        self.assertEqual((rows[0]["phase"], rows[0]["block"], rows[0]["elapsed_ms"],
                          rows[0]["median_ms"], rows[0]["load_before_1m"]),
                         ("warmup", 0, 200.0, 10.0, ""))
        self.assertEqual((rows[5]["phase"], rows[5]["block"], rows[5]["position"],
                          rows[5]["arm"], rows[5]["elapsed_ms"], rows[5]["load_before_1m"]),
                         ("block", 1, 2, "c", 2.0, 2.5))

    def test_block_order_and_nonfinite_samples_are_rejected(self):
        reordered = deepcopy(self.result)
        reordered["blocks"][0]["ms"] = dict(reversed(list(reordered["blocks"][0]["ms"].items())))
        with self.assertRaisesRegex(ValueError, "invalid block"):
            self.rows(reordered)
        for sample in (float("inf"), float("nan"), 0, -1, True):
            with self.subTest(sample=sample):
                invalid = deepcopy(self.result)
                invalid["blocks"][0]["ms"]["native"] = sample
                with self.assertRaisesRegex(ValueError, "invalid block"):
                    self.rows(invalid)

    def test_reported_medians_and_wins_are_recomputed(self):
        for field, value in (("median_ms", {**self.values, "wpo": 7.0}), ("wins", 1)):
            with self.subTest(field=field):
                with self.assertRaisesRegex(ValueError, "timing summary differs"):
                    self.rows({**self.result, field: value})


class EvidenceInputTest(unittest.TestCase):
    def test_archive_pin_checks_bytes_before_interpretation(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "capture.zip"
            path.write_bytes(b"not the retained archive")
            for strips in (False, True):
                with self.subTest(strips=strips), self.assertRaisesRegex(ValueError, "archive SHA-256 differs"):
                    report.verify_path(path, strips=strips)

    def test_strip_receipt_rejects_span_capture_identity(self):
        data = {"revision": report.REVISION, "version": report.VERSION,
                "platform": report.PLATFORM, "cli": report.CLI_SHA256}
        with self.assertRaisesRegex(ValueError, "application capture identity differs"):
            report.verify(lambda _: json.dumps(data).encode(), strips=True)

    def test_duplicate_timing_keys_fail_with_path(self):
        with self.assertRaisesRegex(ValueError, "results.json: duplicate JSON key"):
            report.read_json(lambda _: b'{"wpo":5,"wpo":7}', "results.json")


if __name__ == "__main__":
    unittest.main()
