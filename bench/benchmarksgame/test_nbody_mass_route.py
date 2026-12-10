#!/usr/bin/env python3
"""AI-authored offline tests for the N-body mass strip receipt reader.

The API under test is verify_records(raw: bytes, role: str, steps: int,
label: str) -> dict. All probe records below are synthetic; they do not
launch a benchmark or prove that a generated native route executed.
"""
import unittest

from nbody_mass_route import verify_records


ROLE = '17'
STEPS = 1000
SYMBOL = b'nxls_nx_17_2'


def spec_record(symbol=SYMBOL, active=STEPS, range_refused=0, generic_active=0):
    return (b'loop-strip-spec-probe ' + symbol +
            b' active=%d range-refused=%d generic-active=%d\n' % (active, range_refused, generic_active))


def exit_record(symbol=SYMBOL, refused=0, exits=STEPS, interrupts=0):
    return (b'loop-strip-probe ' + symbol +
            b' refused=%d exits=%d interrupts=%d\n' % (refused, exits, interrupts))


class MassRoute(unittest.TestCase):
    def test_accepts_exact_specialized_outer_route(self):
        for steps in (1, STEPS):
            with self.subTest(steps=steps):
                rows = spec_record(active=steps) + exit_record(exits=steps)
                self.assertIsInstance(verify_records(rows, ROLE, steps, 'synthetic exact'), dict)

    def test_other_well_formed_strips_may_have_different_counts(self):
        inner = b'nxls_nx_17_7'
        other_role = b'nxls_nx_5_2'
        raw = (spec_record(inner, 23, 2, 1) + exit_record(inner, 3, 19, 1) +
               spec_record() + spec_record(other_role, 2) + exit_record(other_role, exits=2) +
               exit_record())
        self.assertIsInstance(verify_records(raw, ROLE, STEPS, 'synthetic neighboring strips'), dict)

    def test_missing_duplicate_or_wrong_symbol_is_rejected(self):
        for name, raw in (
            ('no rows', b''), ('missing spec', exit_record()), ('missing exits', spec_record()),
            ('duplicate spec', spec_record() * 2 + exit_record()),
            ('duplicate exits', spec_record() + exit_record() * 2),
            ('conflicting duplicate', spec_record() + spec_record(active=STEPS-1) + exit_record()),
            ('wrong role', spec_record(b'nxls_nx_7_2') + exit_record(b'nxls_nx_7_2')),
            ('wrong header', spec_record(b'nxls_nx_17_7') + exit_record(b'nxls_nx_17_7')),
            ('unexpected extra output', spec_record() + exit_record() + b'warning: arbitrary stderr\n'),
        ):
            with self.subTest(name=name), self.assertRaises(ValueError):
                verify_records(raw, ROLE, STEPS, name)

    def test_exact_counts_and_zero_failure_counters(self):
        for name, raw in (
            ('too few active', spec_record(active=STEPS-1) + exit_record()),
            ('too many active', spec_record(active=STEPS+1) + exit_record()),
            ('too few exits', spec_record() + exit_record(exits=STEPS-1)),
            ('too many exits', spec_record() + exit_record(exits=STEPS+1)),
            ('range refusal', spec_record(range_refused=1) + exit_record()),
            ('generic route', spec_record(generic_active=1) + exit_record()),
            ('ordinary refusal', spec_record() + exit_record(refused=1)),
            ('interrupt', spec_record() + exit_record(interrupts=1)),
        ):
            with self.subTest(name=name), self.assertRaises(ValueError):
                verify_records(raw, ROLE, STEPS, name)

    def test_malformed_record_does_not_count_as_evidence(self):
        for name, raw in (
            ('negative counter', spec_record(active=-1) + exit_record()),
            ('decimal counter', spec_record().replace(b'active=1000 ', b'active=1000.0 ') + exit_record()),
            ('missing counter', spec_record().replace(b' generic-active=0', b'') + exit_record()),
            ('bad symbol', spec_record(b'nxls_nx_17_bad') + exit_record()),
            ('extra field', spec_record() + exit_record().replace(b'\n', b' noise=0\n')),
            ('malformed other symbol', spec_record() + exit_record() + b'loop-strip-probe nxls_nx_5_2\n'),
        ):
            with self.subTest(name=name), self.assertRaises(ValueError):
                verify_records(raw, ROLE, STEPS, name)


if __name__ == '__main__':
    unittest.main()
