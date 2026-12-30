"""AI-authored negative controls for numeric-prefix comparisons."""
import unittest

from wpo_prefix_guards import compare_prefixes, prefix_reads, verify_probes


class PrefixTests(unittest.TestCase):
    before = (b"/* WPO numeric prefix: reload payloads after aliased writes. */\n"
              b"for (int nxls_j_ = 0; nxls_j_ <= 4; ++nxls_j_)\n"
              b"  if (!bender_checktype(nxls_e2_[nxls_j_], BENDER_NUMBER)) "
              b"return nxls_nx_3_2_c(s, d, nxls_counts_, f, nxls_pc_);\n")
    after = before.replace(b"!bender_checktype(nxls_e2_[nxls_j_], BENDER_NUMBER)",
                           b"(bender_u64(nxls_e2_[nxls_j_]) << 1) > UINT64_C(0xffe0000000000000)")

    def test_exact_substitution(self):
        self.assertEqual(compare_prefixes(self.before, self.after), 1)
        self.assertEqual(compare_prefixes(b"plain", b"plain"), 0)
        for changed in (self.before, self.after + b"extra", self.after.replace(b"e2_", b"e3_"),
                        self.after.replace(b"<= 4", b"<= 5"), self.after.replace(b"ffe", b"fff"),
                        self.after.replace(b"_2_c", b"_3_c")):
            with self.assertRaises(ValueError):
                compare_prefixes(self.before, changed)

    def test_executed_strips(self):
        source = self.before + self.before.replace(b"_3_2_c", b"_4_3_c")
        one = b"numeric-prefix nxls_nx_3_2 reads=20\n"
        two = b"numeric-prefix nxls_nx_4_3 reads=5\n"
        counters = {"nxls_nx_3_2": [10, 0, 0], "nxls_nx_4_3": [1, 0, 0]}
        self.assertEqual(prefix_reads(source, one + two, counters),
                         {"nxls_nx_3_2": 20, "nxls_nx_4_3": 5})
        for log in (b"", one, one + one + two, one + two.replace(b"=5", b"=0"),
                    one + two.replace(b"_4_3", b"_4_4"), one + two + b"numeric-prefix invalid"):
            with self.assertRaises(ValueError):
                prefix_reads(source, log, counters)
        counters["nxls_nx_4_3"] = [0, 0, 0]
        self.assertEqual(prefix_reads(source, one, counters)["nxls_nx_4_3"], 0)
        counters["nxls_nx_3_2"] = [0, 0, 0]
        for log in (one, b""):
            with self.assertRaises(ValueError):
                prefix_reads(source, log, counters)

    def test_paired_counts(self):
        code = dict(previous=self.before, corrected=self.after)
        log = b"numeric-prefix nxls_nx_3_2 reads=20\n"
        runs = {n: {arm: log for arm in code} for n in (1, 2)}
        counts = {n: {arm: {"nxls_nx_3_2": [1, 0, 0]} for arm in code} for n in runs}
        report = verify_probes(code, 1, runs, counts)
        self.assertEqual(report["counts"][2]["corrected"]["nxls_nx_3_2"], 20)
        runs[2]["corrected"] = log.replace(b"20", b"10")
        with self.assertRaises(ValueError):
            verify_probes(code, 1, runs, counts)


if __name__ == "__main__":
    unittest.main()
