"""Reject missing or inconsistent SSA calls in semantic coverage.

AI-authored by OpenAI GPT-6.3 Astra.
"""
import unittest

from wpo_semantic_coverage import check_array_entries, check_dispatch


class DispatchCoverage(unittest.TestCase):
    def setUp(self):
        common = dict(path=[], inputs=[0, 1], **{"callee-op": "const"})
        self.sites = [
            dict(common, id=2, kind="generic", reason="unknown-target"),
            dict(common, id=3, kind="private", target=[0]),
            dict(common, id=4, kind="boxed-target", target=[1], reason="unknown-effects"),
            dict(common, id=5, kind="builtin", intrinsic="length", proof="pair-lengths"),
        ]
        self.unit = {
            "source": "control",
            "definitions": [
                {"path": path, "capture": "verified", "ssa-rows": 6, "ops": {"call": calls, "const": 2}}
                for path, calls in (([], 4), ([0], 0), ([1], 0))
            ],
            "analysis": {
                "storage": {"status": "ok", "dispatch": self.sites},
                "semantic": {"lexical-call-targets": 2, "calls-without-lexical-target": 2},
            },
        }

    def test_all_dispositions(self):
        check_dispatch(self.unit)

    def test_guarded_array_candidates(self):
        self.sites[0].update(block=0, pc=4)
        fallback = {k: self.sites[0][k] for k in ("inputs", "kind", "reason", "block", "pc")}
        edge = dict(id=2, inputs=[0, 1], kind="guarded-array", pc=4, block=0, receiver=0,
                    guard="array", intrinsic="array-invoke", effects=["throw", "suspend", "unknown"],
                    fallback=fallback)
        slot = dict(guards=["array"], width="binary64", sites=1)
        entry = {"status": "ok", "guards": [0], "candidates": [edge], "slot-plan": slot}
        self.unit["definitions"] = self.unit["definitions"][:1]
        self.unit["definitions"][0].update({"ops": {"param": 1}, "array-entry": entry})
        check_array_entries(self.unit)
        for record, key, bad in [(edge, "pc", 7), (edge, "receiver", 1), (edge, "effects", []),
                                 (fallback, "kind", "private"), (slot, "sites", 0),
                                 (slot, "guards", ["number"]), (entry, "guards", [1]),
                                 (entry, "candidates", [edge, edge])]:
            with self.subTest(key=key):
                old, record[key] = record[key], bad
                with self.assertRaises(ValueError):
                    check_array_entries(self.unit)
                record[key] = old

    def test_missing_site(self):
        self.sites.pop()
        with self.assertRaisesRegex(ValueError, "inconsistent dispatch"):
            check_dispatch(self.unit)

    def test_semantic_disagreement(self):
        self.sites[1] = dict(self.sites[0], id=3)
        with self.assertRaisesRegex(ValueError, "inconsistent dispatch"):
            check_dispatch(self.unit)

    def test_bad_sites(self):
        for index, edit in [(0, dict(id=4)), (0, dict(inputs=[-1])), (0, dict(target=[])),
                            (1, dict(target=[8])), (1, dict(reason="open-entry")),
                            (2, dict(reason="unknown-target")), (3, dict(inputs=[0])),
                            (3, dict(proof="unknown"))]:
            with self.subTest(edit=edit):
                original = self.sites[index]
                self.sites[index] = dict(original, **edit)
                with self.assertRaises(ValueError):
                    check_dispatch(self.unit)
                self.sites[index] = original


if __name__ == "__main__":
    unittest.main()
