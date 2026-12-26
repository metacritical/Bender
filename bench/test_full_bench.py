"""AI-authored catalog and reducer tests; no benchmarking toolchains are invoked."""
import contextlib
import io
import subprocess
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import bench_all
import full_catalog as catalog
from full_report import reduce_cell, write
from stalin import suite


class FullBench(unittest.TestCase):
    def test_complete_case_catalog_and_shared_ports(self):
        self.assertEqual([len(rows) for rows in catalog.SUITES.values()], [8, 11, 9, 5, 47])
        self.assertEqual(len(set(suite.OLD) & set(suite.FDLCC)), 11)
        self.assertEqual(len(catalog.ARM_LABELS), 25)
        self.assertTrue(catalog.available('game', 'fasta', 'python'))
        self.assertTrue(catalog.available('game', 'fasta', 'cruby-yjit'))
        self.assertEqual(catalog.extended_id('nbody', 'node'), 'nbody/js')
        self.assertEqual(catalog.extended_id('nbody', 'deno'), 'nbody/deno')
        self.assertTrue(catalog.available('stalin', 'earley', 'stalin'))
        self.assertFalse(catalog.available('stalin', 'earley', 'rust'))

    def test_listing_never_invokes_a_tool(self):
        argv = ['bench', '--list', '--suites', 'ruby-native', '--arms', 'c,stalin']
        with (patch('sys.argv', argv), patch.object(subprocess, 'run', side_effect=AssertionError),
              contextlib.redirect_stdout(io.StringIO()) as output):
            self.assertEqual(bench_all.main(), 0)
        self.assertIn('Workloads: 5', output.getvalue())
        self.assertIn('Missing ports: 5/10', output.getvalue())

    def test_silent_and_partial_samples_are_not_ranked(self):
        entry = dict(suite='stalin', workload='tak', arm='chez', port=True)
        test_run = {'rc': 0, 'ms': 15.0}
        data = {'results': {'tak': {'chez': {'status': 'verified', 'samples': [test_run]}}}}
        self.assertIsNone(reduce_cell(entry, {}, {}, data, 2)['median_ms'])
        self.assertEqual(reduce_cell(entry, {}, {}, data, 1)['median_ms'], 15.0)
        data['results']['tak']['chez']['status'] = 'exit only (no output oracle)'
        self.assertIsNone(reduce_cell(entry, {}, {}, data, 1)['median_ms'])

    def test_reports_every_requested_cell(self):
        entries = catalog.inventory(['c', 'stalin'], ['ruby-native'])
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            self.assertEqual(write(out, entries, ['c', 'stalin'], {}, {}, {}, 2, {}), 0)
            table = (out / 'README.md').read_text()
            csv = (out / 'results.csv').read_text()
        self.assertIn('| hello | — | — |', table)
        self.assertEqual(len(csv.splitlines()), 11)
        self.assertIn('ruby-native,fib-12,stalin,False,no port', csv)

    def test_runner_orders_suites_and_never_runs_globally_missing_arms(self):
        opts = SimpleNamespace(suites=list(catalog.SUITES), arms=['c', 'stalin'],
                               blocks=2, timeout=60, no_build_bender=True,
                               stalin_source=Path('/unused'), require_complete=False)
        entries = catalog.inventory(opts.arms, opts.suites)
        invocations = []

        def invoked(label, command, log, failures):
            invocations.append(label)
            self.assertEqual(command[command.index('--langs') + 1] if label == 'panel'
                             else command[command.index('--arms') + 1], 'c')
            return True

        def stalin_run(*_args):
            invocations.append('stalin')
            return {}

        with (tempfile.TemporaryDirectory() as temp,
              patch.object(bench_all, 'invoke', side_effect=invoked),
              patch.object(catalog, 'load_module') as reference,
              patch.object(suite, 'run', side_effect=stalin_run),
              contextlib.redirect_stdout(io.StringIO())):
            self.assertEqual(bench_all.run(opts, Path(temp), entries), 0)
        self.assertEqual(invocations, ['panel', 'game-build', 'game', 'stalin'])
        reference.return_value.write_verified_stdin.assert_called_once()

    def test_scheme_staging_preserves_non_dialect_comments_and_code(self):
        text = (';;; begin shared section\n(display 1)\n;;; begin Chez\n(display 2)\n'
                ';;; end Chez\n;;; begin Stalin\n(display 3)\n;;; end Stalin\n;;; end shared section\n')
        self.assertIn('(display 2)', suite.select_dialect(text, 'Chez'))
        self.assertNotIn('(display 3)', suite.select_dialect(text, 'Chez'))
        self.assertIn('(display 3)', suite.select_dialect(text, 'Stalin'))
        self.assertIn(';;; begin shared section', suite.select_dialect(text, 'Chez'))
        with self.assertRaisesRegex(ValueError, 'unterminated'):
            suite.select_dialect(';;; begin Chez\n', 'Chez')


if __name__ == '__main__':
    unittest.main()
