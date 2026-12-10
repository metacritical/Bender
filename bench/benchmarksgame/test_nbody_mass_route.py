#!/usr/bin/env python3
"""AI-authored offline tests for the N-body mass strip receipt reader.

The APIs are verify_records(raw, role, steps, label) and
verify_work(raw, role, steps, sites, label). All probe records below are
synthetic; they do not prove that a generated native route executed.
"""
import unittest

from nbody_mass_route import verify_records, verify_work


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


PAIRS = STEPS * 10


def work_record(sites, *, pairs=PAIRS, hits=None):
    if hits is None:
        hits = (PAIRS,) * sites
    fields = b''.join(b' site%d=%d' % (index, hit) for index, hit in enumerate(hits))
    return b'nbody-mass-work-v1 pairs=%d' % pairs + fields + b'\n'


def continuation_load_record(sites, *, inner=2, frame=1):
    inner_hits = (inner,) * sites if isinstance(inner, int) else inner
    frame_hits = (frame,) * sites if isinstance(frame, int) else frame
    fields = b''.join(b' inner%d=%d frame%d=%d' % (i, a, i, b)
                      for i, (a, b) in enumerate(zip(inner_hits, frame_hits)))
    return b'nbody-mass-cont-load-v1' + fields + b'\n'


class MassWork(unittest.TestCase):
    def setUp(self):
        self.route = spec_record() + exit_record()

    def test_exact_pairs_and_each_load_site_for_both_variants(self):
        route = verify_records(self.route, ROLE, STEPS, 'synthetic route only')
        for sites in (2, 6):
            with self.subTest(sites=sites):
                raw = spec_record() + work_record(sites) + exit_record()
                self.assertEqual(verify_work(raw, ROLE, STEPS, sites, 'synthetic exact work'),
                                 {**route, 'pairs': PAIRS, 'load_site_hits': (PAIRS,) * sites})

    def test_full_size_work_accepts_exact_counts_in_both_variants(self):
        for steps, pairs in ((5_000_000, 50_000_000), (8_000_000, 80_000_000)):
            route = spec_record(active=steps) + exit_record(exits=steps)
            for sites in (2, 6):
                with self.subTest(steps=steps, sites=sites):
                    hits = (pairs,) * sites
                    raw = route + work_record(sites, pairs=pairs, hits=hits)
                    self.assertEqual(verify_work(raw, ROLE, steps, sites, 'synthetic full-size'),
                                     {'active': steps, 'range_refused': 0, 'generic_active': 0,
                                      'refused': 0, 'exits': steps, 'interrupts': 0,
                                      'pairs': pairs, 'load_site_hits': hits})

    def test_full_size_work_cannot_be_truncated_or_one_short(self):
        for steps, pairs in ((5_000_000, 50_000_000), (8_000_000, 80_000_000)):
            route = spec_record(active=steps) + exit_record(exits=steps)
            for sites in (2, 6):
                hits = (pairs,) * sites
                good = work_record(sites, pairs=pairs, hits=hits)
                for label, raw in (
                    ('truncated inside final site count', route + good[:-2] + b'\n'),
                    ('truncated final site', route + work_record(sites, pairs=pairs, hits=hits[:-1])),
                    ('final site one short', route + work_record(sites, pairs=pairs,
                                                                 hits=hits[:-1] + (pairs-1,))),
                    ('pair count one short', route + work_record(sites, pairs=pairs-1, hits=hits)),
                    ('entry count one short', spec_record(active=steps-1) + exit_record(exits=steps) + good),
                    ('exit count one short', spec_record(active=steps) + exit_record(exits=steps-1) + good),
                ):
                    with self.subTest(steps=steps, sites=sites, label=label), self.assertRaises(ValueError):
                        verify_work(raw, ROLE, steps, sites, label)

    def test_full_size_stock_continuation_requires_independent_pair_counts(self):
        for steps in (5_000_000,8_000_000):
            with self.subTest(steps=steps):
                routes = spec_record(active=steps+1) + exit_record(refused=1, exits=steps+1)
                pairs = steps*10-3
                work = work_record(6,pairs=pairs,hits=(pairs,)*6)
                frame = b'nbody-mass-frame-v1 pairs=1 inner=2\n'
                loads = continuation_load_record(6)
                exact = verify_work(routes+work+frame+loads,ROLE,steps,6,'observed full stock')
                self.assertEqual(exact['pairs']+exact['frame_pairs']+exact['inner_pairs'],steps*10)
                self.assertEqual(exact['inner_load_site_hits'], (2,) * 6)
                self.assertEqual(exact['frame_load_site_hits'], (1,) * 6)
                for bad in (b'',frame+frame,frame.replace(b'inner=2',b'inner=1'),
                            frame.replace(b'pairs=1 inner=2',b'pairs=2 inner=1')):
                    with self.assertRaises(ValueError):
                        verify_work(routes+work+bad+loads,ROLE,steps,6,'bad continuation record')
                with self.assertRaises(ValueError):
                    verify_work(routes+work_record(2,pairs=pairs,hits=(pairs,)*2)+frame+continuation_load_record(2),
                                ROLE,steps,2,'reuse cannot borrow stock continuation')

    def test_clean_frame_and_continuation_records_report_zero_counts(self):
        frame = b'nbody-mass-frame-v1 pairs=0 inner=0\n'
        for sites in (2, 6):
            with self.subTest(sites=sites):
                raw = self.route + work_record(sites) + frame + continuation_load_record(sites, inner=0, frame=0)
                result = verify_work(raw, ROLE, STEPS, sites, 'clean continuation records')
                self.assertEqual(result['frame_pairs'], 0)
                self.assertEqual(result['inner_pairs'], 0)
                self.assertEqual(result['inner_load_site_hits'], (0,) * sites)
                self.assertEqual(result['frame_load_site_hits'], (0,) * sites)

    def test_continuation_loads_require_exact_per_site_and_per_route_split(self):
        steps = 8_000_000
        pairs = steps*10-3
        route = spec_record(active=steps+1) + exit_record(refused=1, exits=steps+1)
        base = route + work_record(6, pairs=pairs, hits=(pairs,)*6)
        frame = b'nbody-mass-frame-v1 pairs=1 inner=2\n'
        good = continuation_load_record(6)
        for label, extra in (
            ('missing load record', frame),
            ('load record without frame', good),
            ('duplicate load record', frame + good + good),
            ('wrong split with same per-site total', frame + continuation_load_record(6, inner=1, frame=2)),
            ('inner aggregate-preserving skew', frame + continuation_load_record(6, inner=(1, 3, 2, 2, 2, 2))),
            ('frame aggregate-preserving skew', frame + continuation_load_record(6, frame=(0, 2, 1, 1, 1, 1))),
            ('extra index', frame + continuation_load_record(7)),
            ('missing index', frame + continuation_load_record(5)),
            ('duplicate index', frame + good.replace(b' frame5=', b' frame4=')),
        ):
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_work(base + extra, ROLE, steps, 6, label)

    def test_aggregate_equality_cannot_hide_per_site_skew(self):
        for sites in (2, 6):
            hits = (PAIRS-1, PAIRS+1) + (PAIRS,) * (sites-2)
            self.assertEqual(sum(hits), PAIRS * sites)
            with self.subTest(sites=sites), self.assertRaises(ValueError):
                verify_work(self.route + work_record(sites, hits=hits), ROLE, STEPS, sites, 'per-site skew')

    def test_missing_duplicate_or_misindexed_work_records(self):
        good = work_record(2)
        for label, extra in (
            ('no work record', b''), ('duplicate work record', good + good),
            ('conflicting work record', good + work_record(2, pairs=PAIRS+1)),
            ('missing site', good.replace(b' site1=10000', b'')),
            ('duplicate site index', good.replace(b' site1=', b' site0=')),
            ('nonconsecutive site index', good.replace(b' site1=', b' site2=')),
            ('wrong site order', good.replace(b' site0=10000 site1=10000', b' site1=10000 site0=10000')),
            ('too many sites', work_record(6)),
        ):
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_work(self.route + extra, ROLE, STEPS, 2, label)

    def test_wrong_pair_totals_and_noncanonical_records_are_rejected(self):
        good = work_record(2)
        for label, extra in (
            ('pair count low', work_record(2, pairs=PAIRS-1)),
            ('pair count high', work_record(2, pairs=PAIRS+1)),
            ('leading zero', good.replace(b'pairs=10000', b'pairs=010000')),
            ('padded index', good.replace(b' site1=', b' site01=')),
            ('positive sign', good.replace(b' site1=10000', b' site1=+10000')),
            ('noncanonical spacing', good.replace(b' site0=', b'  site0=')),
            ('missing LF', good.rstrip(b'\n')),
            ('CRLF', good.replace(b'\n', b'\r\n')),
        ):
            with self.subTest(label=label), self.assertRaises(ValueError):
                verify_work(self.route + extra, ROLE, STEPS, 2, label)

    def test_exact_work_cannot_rescue_bad_route(self):
        with self.assertRaises(ValueError):
            verify_work(spec_record() + exit_record(interrupts=1) + work_record(2),
                        ROLE, STEPS, 2, 'synthetic interrupted route')


if __name__ == '__main__':
    unittest.main()
