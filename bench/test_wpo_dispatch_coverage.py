"""Reject missing or inconsistent SSA calls in semantic coverage.

AI-authored by OpenAI GPT-6.3 Astra.
"""
import unittest

from wpo_semantic_coverage import check_dispatch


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
