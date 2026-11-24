#!/usr/bin/env python3
"""AI-authored integer/rational binary64 oracle for synthetic TTFX P1."""
from fractions import Fraction
import hashlib
import sys

ONE = 0x3ff0000000000000


def value(bits):
    """Decode a finite nonnegative binary64 word (including negative zero)."""
    if not isinstance(bits, int) or isinstance(bits, bool) or not 0 <= bits < 1 << 64:
        raise ValueError('expected a 64-bit word')
    sign, exp, frac = bits >> 63, (bits >> 52) & 0x7ff, bits & ((1 << 52) - 1)
    if exp == 0x7ff or (sign and (exp or frac)):
        raise ValueError('expected finite nonnegative input')
    if exp == 0:
        return Fraction(frac, 1 << 1074)
    n = (1 << 52) | frac
    shift = exp - 1075
    return Fraction(n << shift, 1) if shift >= 0 else Fraction(n, 1 << -shift)


def round_even(q):
    n, r = divmod(q.numerator, q.denominator)
    return n + (2*r > q.denominator or (2*r == q.denominator and n % 2 == 1))


def encode(x):
    """Round nonnegative rational <= 1 to binary64, ties to even."""
    if not 0 <= x <= 1:
        raise ValueError('out of range')
    if not x:
        return 0
    # Subnormals and the normal/subnormal boundary share this quantization.
    if x < Fraction(1, 1 << 1022):
        return round_even(x * (1 << 1074))
    e = x.numerator.bit_length() - x.denominator.bit_length()
    if x < (Fraction(1 << e) if e >= 0 else Fraction(1, 1 << -e)):
        e -= 1
    scaled = x * (1 << (52 - e))
    mantissa = round_even(scaled)
    if mantissa == 1 << 53:
        mantissa >>= 1
        e += 1
    return ((e + 1023) << 52) | (mantissa - (1 << 52))


def out_quad(bits):
    p = value(bits)
    if p > 1:
        raise ValueError('input outside [0, 1]')
    a = value(encode(1 - p))
    b = value(encode(a * a))
    return encode(1 - b)


def grid_bytes():
    return b''.join(out_quad(encode(Fraction(k, 8))).to_bytes(8, 'big') for k in range(9))


if __name__ == '__main__':
    if len(sys.argv) != 1:
        raise SystemExit('usage: python3 p1_oracle.py')
    data = grid_bytes()
    print('hex=' + data.hex())
    print('sha256=' + hashlib.sha256(data).hexdigest())
