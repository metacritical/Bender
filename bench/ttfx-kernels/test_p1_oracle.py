"""AI-authored tests for the P1 rational oracle; no runtime imports."""
import hashlib
import unittest
from fractions import Fraction
import p1_oracle as o

WORDS = [0x0000000000000000, 0x3fce000000000000, 0x3fdc000000000000,
         0x3fe3800000000000, 0x3fe8000000000000, 0x3feb800000000000,
         0x3fee000000000000, 0x3fef800000000000, 0x3ff0000000000000]


class OracleTest(unittest.TestCase):
    def test_grid_against_plan_and_independent_polynomial(self):
        for k, word in enumerate(WORDS):
            with self.subTest(k=k):
                self.assertEqual(o.out_quad(o.encode(Fraction(k, 8))), word)
                self.assertEqual(o.encode(Fraction(k * (16-k), 64)), word)
        expected = b''.join(w.to_bytes(8, 'big') for w in WORDS)
        self.assertEqual(o.grid_bytes(), expected)
        broken = bytearray(expected)
        broken[10] ^= 1
        self.assertNotEqual(o.grid_bytes(), broken)
        self.assertNotEqual(hashlib.sha256(expected).digest(), hashlib.sha256(broken).digest())

    def test_ties_and_subnormal_boundary(self):
        ulp = Fraction(1, 1 << 52)
        self.assertEqual(o.encode(1 - ulp / 4), o.ONE)
        self.assertEqual(o.encode(1 - ulp / 4 * 3), o.ONE - 2)
        self.assertEqual(o.encode(Fraction(1, 1 << 1075)), 0)
        self.assertEqual(o.encode(Fraction(3, 1 << 1075)), 2)
        self.assertEqual(o.encode(Fraction((1 << 53)-1, 1 << 1075)), 1 << 52)

    def test_boundaries_and_invalid(self):
        self.assertEqual(o.out_quad(0x8000000000000000), 0)
        self.assertEqual(o.out_quad(1), 0)
        self.assertEqual(o.out_quad(o.ONE), o.ONE)
        for bits in [o.ONE + 1, 0xbff0000000000000, 0x7ff0000000000000,
                     0x7ff8000000000000, -1, 1 << 64, True]:
            with self.subTest(bits=bits), self.assertRaises(ValueError):
                o.out_quad(bits)

    def test_staged_rounding_differs_from_algebraic_shortcut(self):
        # Smallest subnormal is lost in the first subtraction, whereas the
        # single-rounded polynomial remains nonzero.
        self.assertEqual(o.out_quad(1), 0)
        p = o.value(1)
        self.assertEqual(o.encode(p * (2-p)), 2)


if __name__ == '__main__':
    unittest.main()
