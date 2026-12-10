#!/usr/bin/env python3
"""AI-authored offline unit tests for warm hex duration and sample receipts."""
from copy import deepcopy
from hashlib import sha256
import unittest

from hex_warm_receipt import check_sample, parse_duration


ARMS = (
    'bender-aot-stock', 'julia', 'c', 'bender-aot-clz', 'sbcl', 'rust',
    'bender-aot-number', 'bender-vm',
)
ORACLE = b'1000 1046152611483007\n'
LOW_NS = 100_000
HIGH_NS = 60_000_000_000
WALL_LIMIT = 90_000_000_000
SKEW_LIMIT = 10_000_000


def marker(arm, mode, ns):
    hz = 1_000_000 if arm == 'sbcl' else 1_000_000_000
    ticks, remainder = divmod(ns, 1_000_000_000 // hz)
    if remainder:
        raise ValueError('test duration cannot be represented by this clock')
    return f'hex-warm-v1 {mode} 64 {ticks} {hz}\n'.encode('ascii')


def make_sample(arm='c', mode='synthetic', ns=125_000):
    launch = {'argv':['/fake/tool', '/fake/ordered-input'], 'cwd':'/fake/work',
              'env':{'HEX_WARM_CLOCK':mode, 'LC_ALL':'C'}}
    stdout, stderr = ORACLE, marker(arm, mode, ns)
    start = 123_000_000_000
    outer = 2_000_000
    receipt = {**deepcopy(launch), 'exit':0, 'stdout_bytes':len(stdout),
               'stdout_sha256':sha256(stdout).hexdigest(), 'stderr_sha256':sha256(stderr).hexdigest(),
               'outer_wall_ns':outer, 'before_wall_epoch_ns':start, 'after_wall_epoch_ns':start+outer}
    return receipt, stdout, stderr, launch


class Duration(unittest.TestCase):
    def test_exact_endpoints_and_synthetic_sentinel_for_each_arm(self):
        for arm in ARMS:
            for mode, ns in (('monotonic',LOW_NS), ('monotonic',HIGH_NS), ('synthetic',125_000)):
                with self.subTest(arm=arm, mode=mode, ns=ns):
                    self.assertEqual(parse_duration(arm, mode, marker(arm,mode,ns)), ns)

    def test_just_outside_duration_bounds_and_bad_sentinel(self):
        for arm, quantum in (('c',1), ('sbcl',1000)):
            for mode, ns in (('monotonic',LOW_NS-quantum), ('monotonic',HIGH_NS+quantum),
                             ('synthetic',125_000+quantum)):
                with self.subTest(arm=arm, ns=ns), self.assertRaises(ValueError):
                    parse_duration(arm, mode, marker(arm,mode,ns))

    def test_units_modes_and_arms_cannot_be_substituted(self):
        unit_c = marker('c','monotonic',125_000)
        unit_sbcl = marker('sbcl','monotonic',125_000)
        for arm, mode, raw in (
            ('sbcl','monotonic',unit_c), ('rust','monotonic',unit_sbcl),
            ('unknown','monotonic',unit_c), ('c','wall',unit_c),
            ('c','synthetic',unit_c), ('c','monotonic',marker('c','synthetic',125_000)),
        ):
            with self.subTest(arm=arm, mode=mode, raw=raw), self.assertRaises(ValueError):
                parse_duration(arm, mode, raw)

    def test_exact_wire_syntax(self):
        raw = marker('c','monotonic',125_000)
        for changed in (
            b'', b' '+raw, raw.rstrip(b'\n'), raw.replace(b'\n',b'\r\n'), raw+raw,
            raw.replace(b' 64 ',b' 63 '), raw.replace(b' 64 ',b'  64 '),
            raw.replace(b'125000',b'0125000'), raw.replace(b'125000',b'+125000'),
            raw.replace(b'125000',b'125000.0'), raw.replace(b'125000',b'0'),
            raw.replace(b'125000',b'9'*60), raw+b'warning\n',
        ):
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                parse_duration('c','monotonic',changed)


class Sample(unittest.TestCase):
    def setUp(self):
        self.receipt, self.stdout, self.stderr, self.launch = make_sample()

    def check(self, receipt=None, stdout=None, stderr=None):
        return check_sample('c', self.receipt if receipt is None else receipt,
                            self.stdout if stdout is None else stdout,
                            self.stderr if stderr is None else stderr,
                            ORACLE, self.launch, mode='synthetic')

    def test_synthetic_envelope_and_monotonic_upper_wall_endpoint(self):
        start = self.receipt['before_wall_epoch_ns']
        stop = self.receipt['after_wall_epoch_ns']
        self.assertEqual(self.check(), (125_000,start,stop))
        receipt, stdout, stderr, launch = make_sample('sbcl','monotonic',HIGH_NS)
        start = receipt['before_wall_epoch_ns']
        receipt.update(outer_wall_ns=WALL_LIMIT, after_wall_epoch_ns=start+WALL_LIMIT)
        self.assertEqual(check_sample('sbcl',receipt,stdout,stderr,ORACLE,launch,mode='monotonic'),
                         (HIGH_NS,start,start+WALL_LIMIT))

    def test_rehashed_output_mutation_does_not_match_independent_oracle(self):
        stdout = ORACLE.replace(b'3007', b'3008')
        self.assertNotEqual(stdout, ORACLE)
        self.assertEqual(len(stdout), len(ORACLE))
        receipt = {**self.receipt, 'stdout_sha256':sha256(stdout).hexdigest()}
        with self.assertRaises(ValueError):
            self.check(receipt, stdout=stdout)

    def test_length_and_hash_are_verified(self):
        # Historical R41 shape has no serialized length; exact bytes still match.
        original = {k:v for k,v in self.receipt.items() if k != 'stdout_bytes'}
        self.assertEqual(self.check(original), self.check())
        for key, invalid in (('stdout_bytes',len(ORACLE)-1), ('stdout_bytes',float(len(ORACLE))),
                             ('stdout_sha256','0'*64), ('stderr_sha256','0'*64)):
            with self.subTest(key=key, invalid=invalid), self.assertRaises(ValueError):
                self.check({**self.receipt,key:invalid})

    def test_launch_metadata_and_exit_must_match_exactly(self):
        for key, invalid in (
            ('argv',['/fake/other', '/fake/ordered-input']), ('cwd','/fake/other-work'),
            ('env',{**self.launch['env'], 'added':'1'}), ('env',{**self.launch['env'], 'LC_ALL':'en_US'}),
            ('exit',False), ('exit',0.0), ('exit',1),
        ):
            with self.subTest(key=key, invalid=invalid), self.assertRaises(ValueError):
                self.check({**self.receipt,key:invalid})

    def test_rehashed_malformed_marker_is_not_a_valid_sample(self):
        stderr = self.stderr.replace(b' 64 ',b' 1 ')
        with self.assertRaises(ValueError):
            self.check({**self.receipt,'stderr_sha256':sha256(stderr).hexdigest()},stderr=stderr)

    def test_wall_bounds_types_and_clock_steps(self):
        start = self.receipt['before_wall_epoch_ns']
        outer = self.receipt['outer_wall_ns']
        for updates in (
            {'outer_wall_ns':124_999},
            {'outer_wall_ns':WALL_LIMIT+1, 'after_wall_epoch_ns':start+WALL_LIMIT+1},
            {'outer_wall_ns':True}, {'outer_wall_ns':float(outer)},
            {'before_wall_epoch_ns':True}, {'before_wall_epoch_ns':float(start)},
            {'after_wall_epoch_ns':True}, {'after_wall_epoch_ns':float(start+outer)},
            {'before_wall_epoch_ns':0, 'after_wall_epoch_ns':outer},
            {'after_wall_epoch_ns':start-1},
            {'after_wall_epoch_ns':start+outer+SKEW_LIMIT+1},
            {'outer_wall_ns':SKEW_LIMIT+1, 'after_wall_epoch_ns':start},
        ):
            with self.subTest(updates=updates), self.assertRaises(ValueError):
                self.check({**self.receipt,**updates})
        self.assertEqual(self.check({**self.receipt,'after_wall_epoch_ns':start+outer+SKEW_LIMIT}),
                         (125_000,start,start+outer+SKEW_LIMIT))
        self.assertEqual(self.check({**self.receipt,'outer_wall_ns':125_000,'after_wall_epoch_ns':start+125_000}),
                         (125_000,start,start+125_000))


if __name__ == '__main__':
    unittest.main()
