#!/usr/bin/env python3
"""AI-authored offline tests for the N-body mass-reuse state witness.

Only synthetic completed-process records are used. The checkout driver is
loaded as a module, not invoked as a command; no Bender children are run.
"""
import importlib.util
from hashlib import sha256
import math
from pathlib import Path
import struct
from types import SimpleNamespace
import unittest
from unittest.mock import patch


ORACLE = b'-0.169075164\n-0.169087605\n'
VALUES = [1.0, -0.0, 0.0, -2.5, math.ldexp(1.0, -1074)] + [0.5] * 30


def record(values=VALUES, *, stdout=None, stderr=b'', returncode=0):
    if stdout is None:
        stdout = ORACLE + ''.join(x.hex() + '\n' for x in values).encode('ascii')
    return SimpleNamespace(stdout=stdout, stderr=stderr, returncode=returncode)


def replace_field(result, index, replacement):
    lines = result.stdout.splitlines(keepends=True)
    lines[2 + index] = replacement
    return record(stdout=b''.join(lines))


class MassState(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = Path(__file__).resolve().with_name('check-nbody-mass.py')
        spec = importlib.util.spec_from_file_location('nbody_mass_fixture', path)
        cls.module = importlib.util.module_from_spec(spec)
        with patch('subprocess.Popen', side_effect=AssertionError('offline parser launched a child')):
            spec.loader.exec_module(cls.module)

    def parse(self, result):
        return self.module.read_state(result, ORACLE, 'offline state fixture')

    def test_exact_order_and_hex_spelling_are_value_based(self):
        result = record()
        want = struct.pack('>35d', *VALUES)
        decoded = self.parse(result)
        self.assertEqual(len(decoded), 35 * 8)
        self.assertEqual(decoded, want)
        # Libcs can choose different exact significand/exponent spellings.
        self.assertEqual(self.parse(replace_field(result, 0, b'0x0.8p+1\n')), want)

    def test_short_long_truncated_and_diagnostic_output_are_invalid(self):
        output = record().stdout
        malformed = (
            record(VALUES[:-1]), record(VALUES + [1.0]), record(stdout=output[:-1]),
            record(stdout=output + b'\n'), record(stdout=b'debug\n' + output),
            record(stdout=output.replace(b'-0.169087605', b'-0.169087606', 1)),
            record(stderr=b'unexpected diagnostic\n'), record(returncode=1),
        )
        for result in malformed:
            with self.subTest(result=result), self.assertRaises(ValueError):
                self.parse(result)

    def test_junk_nonfinite_and_overflow_are_value_errors(self):
        for raw in (
            b'1.0\n', b'0x1p0\n', b'0x1p+0 \n', b'0x1p+0\r\n', b'0x1p+0\xff\n',
            b'0x1p+0junk\n', b'inf\n', b'-inf\n', b'nan\n', b'0x1p+1024\n', b'0x1p+9999999999999999999999999\n',
        ):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                self.parse(replace_field(record(), 0, raw))

    def test_signed_zero_survives_and_comparison_distinguishes_it(self):
        negative = self.parse(record())
        positive = self.parse(replace_field(record(), 1, b'0x0p+0\n'))
        self.assertEqual(negative[8:16], bytes.fromhex('8000000000000000'))
        self.assertEqual(positive[8:16], bytes(8))
        self.assertEqual(negative[:8] + negative[16:], positive[:8] + positive[16:])
        self.module.equal_state(negative, negative, 'unchanged')
        with self.assertRaisesRegex(ValueError, 'binary64 state differs'):
            self.module.equal_state(positive, negative, 'only zero sign changed')

    def test_one_ulp_differs_with_identical_energy_lines(self):
        baseline = record()
        mutated = replace_field(baseline, 0, (math.nextafter(1.0, math.inf).hex() + '\n').encode('ascii'))
        self.assertEqual(mutated.stdout.splitlines(keepends=True)[:2], ORACLE.splitlines(keepends=True))
        parsed, expected = self.parse(mutated), self.parse(baseline)
        self.assertNotEqual(parsed[:8], expected[:8])
        self.assertEqual(parsed[8:], expected[8:])
        with self.assertRaisesRegex(ValueError, 'binary64 state differs'):
            self.module.equal_state(parsed, expected, 'one ULP changed')
        digest = sha256(baseline.stdout).digest()
        self.module.state_controls(baseline, ORACLE)
        self.assertEqual(sha256(baseline.stdout).digest(), digest)
        # A no-op comparator must make the checked-in self-control fail.
        with patch.object(self.module, 'equal_state', return_value=None), self.assertRaises(ValueError):
            self.module.state_controls(baseline, ORACLE)


if __name__ == '__main__':
    unittest.main()
