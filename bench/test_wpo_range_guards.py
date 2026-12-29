"""AI-authored attribution checks for speculative conversion comparisons."""
import unittest

from wpo_range_guards import compare, compare_helpers, compare_decoders


class RangeGuardTests(unittest.TestCase):
    mask = b"#ifndef NXLS_SPEC_INTEGRAL\nbody mask\n#endif\n"
    shift = mask.replace(b"mask", b"shift")
    bare = b"if (!nxls_inrange_(nxls_d2_, 0, 9, 0, &i)) break;\n"
    guarded = bare.replace(b"if (", b"if (!nxls_spec_integral_(nxls_d2_) || ")

    def test_attribution(self):
        self.assertEqual(compare(self.bare, self.mask + self.guarded), 1)
        self.assertEqual(compare_helpers((self.mask + self.guarded) * 2,
                                         (self.shift + self.guarded) * 2), 2)
        self.assertEqual(compare_helpers(b"unchanged", b"unchanged"), 0)

    def test_reject_mixed_controls(self):
        before = self.mask + self.guarded
        after = self.shift + self.guarded
        for bad in (before, after + b"extra", self.shift + self.bare, self.guarded,
                    after.replace(b"d2_", b"d3_", 1), after + self.mask):
            with self.assertRaises(ValueError):
                compare_helpers(before, bad)
        for bad in (self.mask + self.bare, after + b"extra", after.replace(b"d2_", b"d3_", 1)):
            with self.assertRaises(ValueError):
                compare(self.bare, bad)

    def test_decode_attribution(self):
        helper = b"#ifndef NXLS_RANGE_DECODE\nbody\n#endif\n"
        old = self.shift + self.guarded.replace(b"0, 9, 0, &i", b"-3.0, 9.0, 1, &nxls_d2_l")
        new = self.shift + helper + b"if (!nxls_decode_(nxls_d2_, -3, 9, 1, -3.0, &nxls_d2_l)) break;\n"
        self.assertEqual(compare_decoders(old * 2, new * 2), 2)
        for bad in (new.replace(b"9,", b"8,"), new.replace(b"-3.0", b"3.0"),
                    new.replace(b"1,", b"0,"), new.replace(b"d2_l", b"d4_l"),
                    new.replace(helper, b""), new + b"extra"):
            with self.assertRaises(ValueError):
                compare_decoders(old, bad)


if __name__ == "__main__":
    unittest.main()
