#!/usr/bin/env python3
"""AI-authored writer-shaped LRU receipt tests; no benchmark is launched."""
import hashlib
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from lru_raw_receipts import CASE, audit


ARMS = ('stock', 'count', 'limbs', 'both')
ORDERS = (
    'both limbs count stock',
    'stock count both limbs', 'count limbs stock both',
    'limbs both count stock', 'both stock limbs count',
    'limbs both count stock', 'both stock limbs count',
    'stock count both limbs', 'count limbs stock both',
)
ARGS = ['1000', '10000000']
STDOUT = b'1001697\n8998303\n'
LIMIT = 240 * 10**9


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False) + '\n', encoding='utf-8')


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


class RawReceipts(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory(prefix='bender-lru-raw-test-')
        self.addCleanup(temp.cleanup)
        work = Path(temp.name).resolve(strict=True)
        self.root = work / 'packet'
        self.root.mkdir()
        self.trials = self.root / 'trials'
        self.trials.mkdir()
        inputs = work / 'inputs'
        inputs.mkdir()
        self.oracle = inputs / '1000_10000000_out'
        self.oracle.write_bytes(STDOUT)
        engine = inputs / 'synthetic-engine.py'
        engine.write_bytes(b'# Synthetic identity, never executed.\n')
        pins = {str(self.oracle): digest(STDOUT), str(engine): digest(engine.read_bytes())}
        env = {'BENDER_NUM_THREADS':'1', 'BENDER_JIT':'off', 'BENDER_NO_PROFILE':'1',
               'BENDER_LANES':'0', 'LC_ALL':'C'}
        for key, name in (('HOME','home'), ('TMPDIR','tmp'), ('XDG_CACHE_HOME','cache')):
            directory = self.root / name
            directory.mkdir()
            env[key] = str(directory)
        self.launches = {}
        self.apps = {}
        for arm in ARMS:
            app = inputs / arm
            app.write_bytes(f'synthetic app identity for {arm}\n'.encode('ascii'))
            pins[str(app)] = digest(app.read_bytes())
            self.apps[arm] = app
            self.launches[arm] = {
                'argv':[str(app), *ARGS], 'env':env.copy(), 'cwd':str(self.root),
                'oracle':str(self.oracle), 'comparison':'exact', 'tolerance':0,
                'output_bytes':len(STDOUT), 'output_sha256':digest(STDOUT),
                'stderr_sha256':digest(b''),
            }
        self.prep = self.root / 'preparation.json'
        self.preparation = {
            'head':'06abcc4125c7a4677c85e7601719d2fc3378f8c0',
            'scope':'LRU 2x2: redundant live count x exact LCG limbs; whole process',
            'pins':pins, 'args':ARGS.copy(), 'timing_engine':str(engine),
            'rows':{CASE:{'schedule':[line.split() for line in ORDERS],
                          'comparisons':{arm:{'launch':launch} for arm, launch in self.launches.items()}}},
        }
        write_json(self.prep, self.preparation)
        self.preparation_sha = digest(self.prep.read_bytes())
        self.blocks = []
        for block, order in enumerate(map(str.split, ORDERS)):
            for attempt in range(2 if block == 3 else 1):
                self.write_attempt(block, attempt, order)
        self.measurement = self.root / 'measurement.json'
        self.packet = {
            'quiet_readings':[{'window':i, 'processes_over_15_percent':[
                {'pid':10, 'command':'WindowServer', 'cpu_percent':30.0, 'excluded':True}
            ]} for i in (1,2)],
            'blocks':self.blocks,
        }
        write_json(self.measurement, self.packet)

    def trial_path(self, block, attempt, arm, suffix='json'):
        return self.trials / f'{CASE}-{block:03d}-{attempt}-{arm}.{suffix}'

    def write_attempt(self, block, attempt, order):
        dirty = block == 3 and attempt == 0
        times = dict(zip(ARMS, (1000,800,900,720) if block and not dirty else (31,29,23,19)))
        processes = [{'pid':10, 'command':'WindowServer', 'cpu_percent':30.0, 'exempt':True}]
        if dirty:
            processes += [{'pid':20, 'command':'unrelated worker', 'cpu_percent':41.0, 'exempt':False}]
        for arm in order:
            launch = self.launches[arm]
            write_json(self.trial_path(block, attempt, arm), {
                **{key:launch[key] for key in ('argv','env','cwd')},
                'exit':0, 'elapsed_ns':times[arm], 'stdout_sha256':digest(STDOUT),
                'stderr_sha256':digest(b''),
            })
            self.trial_path(block, attempt, arm, 'stdout').write_bytes(STDOUT)
            self.trial_path(block, attempt, arm, 'stderr').write_bytes(b'')
        self.blocks.append({'case':CASE, 'block':block, 'attempt':attempt, 'order':order,
                            'ns':times, 'flagged':dirty, 'samples':[
                                {'time_ns':1000 + len(self.blocks), 'processes_over_15_percent':processes},
                            ]})

    def read(self, preparation_sha=None):
        with patch('subprocess.Popen', side_effect=AssertionError('receipt audit attempted to launch a process')):
            return audit(self.root, self.preparation_sha if preparation_sha is None else preparation_sha)

    def test_complete_with_retry_and_240_second_boundary(self):
        self.set_elapsed(8, 0, 'stock', LIMIT)
        result = self.read()
        self.assertEqual(result['preparation_sha256'], self.preparation_sha)
        self.assertEqual(list(result['raw_ns_by_block']), list(range(1,9)))
        self.assertEqual(result['raw_ns_by_block'][3], dict(zip(ARMS, (1000,800,900,720))))
        self.assertEqual(result['raw_ns_by_block'][8]['stock'], LIMIT)
        self.assertEqual(result['paired_contrasts']['count/stock']['block_ratios'][:7], ['4/5']*7)
        self.assertEqual(result['multiplicative_interaction']['median'], '1')
        self.assertEqual(result['accepted_wins'], 0)

    def set_elapsed(self, block, attempt, arm, elapsed):
        path = self.trial_path(block, attempt, arm)
        trial = read_json(path)
        trial['elapsed_ns'] = elapsed
        write_json(path, trial)
        row = next(r for r in self.blocks if (r['block'],r['attempt']) == (block,attempt))
        row['ns'][arm] = elapsed
        write_json(self.measurement, self.packet)

    def test_wrong_output_even_in_discarded_attempt(self):
        path = self.trial_path(3, 0, 'both', 'stdout')
        bad = b'1001698\n8998302\n'
        path.write_bytes(bad)
        trial = self.trial_path(3, 0, 'both')
        write_json(trial, {**read_json(trial), 'stdout_sha256':digest(bad)})
        with self.assertRaises(ValueError):
            self.read()

    def test_elapsed_must_match_summary(self):
        trial = self.trial_path(1, 0, 'stock')
        write_json(trial, {**read_json(trial), 'elapsed_ns':1200})
        with self.assertRaises(ValueError):
            self.read()

    def test_elapsed_above_original_timeout(self):
        self.set_elapsed(1, 0, 'stock', LIMIT + 1)
        with self.assertRaises(ValueError):
            self.read()

    def test_trial_metadata_must_match_preparation(self):
        path = self.trial_path(1, 0, 'limbs')
        original = read_json(path)
        for key, value in (
            ('argv',self.launches['count']['argv']), ('cwd',str(self.root.parent)),
            ('env',{**original['env'], 'BENDER_JIT':'on'}), ('exit',False),
        ):
            with self.subTest(key=key):
                write_json(path, {**original,key:value})
                with self.assertRaises(ValueError):
                    self.read()

    def test_preparation_must_match_external_digest_and_exact_shape(self):
        write_json(self.prep, {**self.preparation, 'unexpected':True})
        with self.assertRaises(ValueError):
            self.read()
        with self.assertRaises(ValueError):
            self.read(digest(self.prep.read_bytes()))

    def test_pinned_artifact_drift(self):
        self.apps['limbs'].write_bytes(b'changed synthetic bytes\n')
        with self.assertRaises(ValueError):
            self.read()

    def test_launch_artifact_must_be_pinned(self):
        self.preparation['pins'].pop(str(self.apps['count']))
        write_json(self.prep, self.preparation)
        with self.assertRaises(ValueError):
            self.read(digest(self.prep.read_bytes()))

    def test_forged_sample_exemption(self):
        dirty = next(r for r in self.blocks if (r['block'],r['attempt']) == (3,0))
        dirty['samples'][0]['processes_over_15_percent'][-1]['exempt'] = True
        dirty['flagged'] = False
        write_json(self.measurement, self.packet)
        with self.assertRaises(ValueError):
            self.read()

    def test_trial_symlink_with_correct_bytes(self):
        trial = self.trial_path(1, 0, 'stock', 'stdout')
        trial.unlink()
        trial.symlink_to(self.oracle)
        with self.assertRaises(ValueError):
            self.read()

    def test_trial_hardlink_with_correct_bytes(self):
        a = self.trial_path(1, 0, 'stock', 'stdout')
        b = self.trial_path(1, 0, 'count', 'stdout')
        b.unlink()
        os.link(a, b)
        with self.assertRaises(ValueError):
            self.read()

    def test_extra_trial_file(self):
        (self.trials / 'unexpected.json').write_bytes(b'{}\n')
        with self.assertRaises(ValueError):
            self.read()


if __name__ == '__main__':
    unittest.main()
