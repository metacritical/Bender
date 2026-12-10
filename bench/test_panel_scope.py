#!/usr/bin/env python3
"""AI-authored offline checks for benchmark inventory and work classifications."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from micro_fib_policy import review as review_fibonacci
from micro_matrix_io_policy import reviews as review_matrix_io
from micro_parse_policy import review as review_parse
from micro_quicksort_policy import review as review_quicksort
from micro_scalar_policy import reviews as review_scalar
from panel_scope import ROOT, check_order, extension_pins, report


MICRO = (
    'recursion_fibonacci', 'parse_integers', 'userfunc_mandelbrot',
    'recursion_quicksort', 'iteration_pi_sum', 'matrix_statistics',
    'matrix_multiply', 'print_to_file',
)
GAME = (
    'fasta', 'binary-trees', 'mandelbrot', 'revcomp', 'k-nucleotide',
    'regex-redux', 'nbody', 'spectralnorm', 'fannkuch',
)
EXTENDED = (
    'binarytrees', 'merkletrees', 'nbody', 'spectral-norm', 'fannkuch-redux',
    'nsieve', 'lru', 'coro-prime-sieve', 'json-serde', 'sha256', 'opensimplex',
)
STOCK = {'julia', 'sbcl', 'c', 'rust'}
SERIAL = 'sbcl-upstream-serial-branch'


class PanelScope(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with patch('subprocess.Popen', side_effect=AssertionError('inventory launched a child')):
            cls.inventory = report()
        cls.panels = cls.inventory['panels']

    def rows(self, panel):
        return self.panels[panel]['rows']

    def cell(self, panel, row, arm):
        return self.rows(panel)[row]['comparators'][arm]

    def test_canonical_rows_and_arm_enrollment(self):
        self.assertEqual(set(self.panels), {'micro', 'game', 'extended'})
        for panel, reviewed in (('micro', MICRO), ('game', GAME), ('extended', EXTENDED)):
            self.assertEqual(tuple(self.rows(panel)), reviewed, panel)
            for row, entry in self.rows(panel).items():
                arms = STOCK.copy()
                if panel == 'game':
                    arms.add('sbcl-best')
                if panel == 'extended' and row in ('spectral-norm', 'fannkuch-redux'):
                    arms.add(SERIAL)
                self.assertEqual(set(entry['comparators']), arms, (panel, row))

    def test_inventory_awards_no_wins(self):
        self.assertEqual(self.inventory['accepted_wins'], 0)
        for panel in self.panels.values():
            for row in panel['rows'].values():
                for cell in row['comparators'].values():
                    self.assertIs(cell['accepted_win'], False)
                    self.assertEqual(cell['measurement'], 'not-enrolled')
                    self.assertIn('target', cell)
        for row in MICRO:
            for arm in STOCK:
                with self.subTest(row=row, arm=arm):
                    self.assertIsNone(self.cell('micro', row, arm)['target'])

    def test_fibonacci_source_work_is_not_timing_enrollment(self):
        row = self.rows('micro')['recursion_fibonacci']
        work = row['source_work']
        for key, expected in (('argument', 20), ('result', 6765),
                              ('logical_nodes', 21891), ('source_reference_pins', 5)):
            with self.subTest(source_field=key):
                self.assertIs(type(work[key]), int)
                self.assertEqual(work[key], expected)
        self.assertIsInstance(work['baseline'], dict)
        self.assertTrue(work['baseline'])
        for arm in STOCK:
            with self.subTest(arm=arm):
                cell = row['comparators'][arm]
                batched = arm in ('c', 'rust')
                self.assertEqual(cell['classification'], 'inequivalent-timing-unit' if batched else 'timing-review-pending')
                self.assertIs(type(cell['timed_calls_per_sample']), int)
                self.assertEqual(cell['timed_calls_per_sample'], 1000 if batched else 1)
                self.assertIsNone(cell['target'])
                self.assertEqual(cell['measurement'], 'not-enrolled')
                self.assertIs(cell['accepted_win'], False)

    def test_fibonacci_review_refuses_any_changed_source_pin(self):
        files = ('bender/perf.ben', 'c/perf.c', 'julia/perf.jl', 'rust/src/main.rs', 'sbcl/perf.lisp')
        upstream = ROOT/'bench/micro/upstream'
        with TemporaryDirectory() as directory:
            copy = Path(directory).resolve()/'upstream'
            for name in files:
                target = copy/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((upstream/name).read_bytes())
            review_fibonacci(copy)
            for name in files:
                with self.subTest(source=name):
                    target = copy/name
                    clean = target.read_bytes()
                    target.write_bytes(clean+b'\n')
                    try:
                        with self.assertRaisesRegex(ValueError, 'Fibonacci review source drift'):
                            review_fibonacci(copy)
                    finally:
                        target.write_bytes(clean)

    def test_stock_parse_does_not_share_inputs_or_elapsed_units(self):
        row = self.rows('micro')['parse_integers']
        work = row['source_work']
        self.assertIs(type(work['logical_batch']), int)
        self.assertEqual(work['logical_batch'], 1000)
        self.assertEqual(work['alphabet'], 'unsigned 32-bit hexadecimal')
        self.assertIs(type(work['source_reference_pins']), int)
        self.assertEqual(work['source_reference_pins'], 7)
        self.assertEqual(work['baseline']['round_trips_per_sample'], 1000)
        for account in [work['baseline'], *row['comparators'].values()]:
            for field in ('formatter', 'parser'):
                self.assertIsInstance(account[field], str)
                self.assertTrue(account[field].strip(), field)
        for arm in STOCK:
            with self.subTest(arm=arm):
                cell = row['comparators'][arm]
                batched = arm in ('c', 'rust')
                self.assertEqual(cell['classification'], 'inequivalent-stock-input')
                self.assertIs(type(cell['round_trips_per_sample']), int)
                self.assertEqual(cell['round_trips_per_sample'], 100000 if batched else 1000)
                self.assertIs(type(cell['elapsed_divisor']), int)
                self.assertEqual(cell['elapsed_divisor'], 100 if batched else 1)
                self.assertIsNone(cell['target'])
                self.assertEqual(cell['measurement'], 'not-enrolled')
                self.assertIs(cell['accepted_win'], False)

    def test_parse_review_refuses_changed_c_formatter_and_parser_source(self):
        files = ('bender/perf.ben', 'c/perf.c', 'julia/perf.jl', 'rust/src/main.rs',
                 'sbcl/perf.lisp', 'rust/src/util.rs', 'rust/Cargo.toml')
        upstream = ROOT/'bench/micro/upstream'
        with TemporaryDirectory() as directory:
            copy = Path(directory).resolve()/'upstream'
            for name in files:
                target = copy/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((upstream/name).read_bytes())
            review_parse(copy)
            source = copy/'c/perf.c'
            source.write_bytes(source.read_bytes()+b'\n/* changed parse source */\n')
            with self.assertRaises(ValueError):
                review_parse(copy)

    def test_quicksort_shared_pivot_does_not_match_stock_inputs(self):
        row = self.rows('micro')['recursion_quicksort']
        work = row['source_work']
        self.assertIs(type(work['length']), int)
        self.assertEqual(work['length'], 5000)
        self.assertEqual(work['pivot'], 'lower-center')
        self.assertIs(type(work['source_reference_pins']), int)
        self.assertEqual(work['source_reference_pins'], 7)
        self.assertIsInstance(work['baseline'], dict)
        for arm, account in [('bender', work['baseline']), *row['comparators'].items()]:
            with self.subTest(arm=arm):
                for field in ('timed_scope', 'rng'):
                    self.assertIsInstance(account[field], str)
                    self.assertTrue(account[field].strip(), field)
                if arm != 'bender':
                    self.assertEqual(account['classification'], 'inequivalent-stock-input')
                    self.assertIsNone(account['target'])
                    self.assertEqual(account['measurement'], 'not-enrolled')
                    self.assertIs(account['accepted_win'], False)

    def test_quicksort_review_refuses_changed_rust_rng_helper(self):
        files = ('bender/perf.ben', 'c/perf.c', 'julia/perf.jl', 'rust/src/main.rs',
                 'sbcl/perf.lisp', 'rust/src/util.rs', 'rust/Cargo.toml')
        upstream = ROOT/'bench/micro/upstream'
        with TemporaryDirectory() as directory:
            copy = Path(directory).resolve()/'upstream'
            for name in files:
                target = copy/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((upstream/name).read_bytes())
            review_quicksort(copy)
            helper = copy/'rust/src/util.rs'
            helper.write_bytes(helper.read_bytes()+b'\n')
            with self.assertRaises(ValueError):
                review_quicksort(copy)

    def test_scalar_source_work_keeps_stock_timing_dispositions(self):
        for row, expected, inequivalent in (
            ('userfunc_mandelbrot', {'grid':[21,26], 'escape_limit':80, 'historical_update_total':14791},
             {'julia', 'c', 'rust'}),
            ('iteration_pi_sum', {'passes':500, 'terms_per_pass':10000, 'intended_terms':5000000},
             {'rust'}),
        ):
            with self.subTest(row=row):
                data = self.rows('micro')[row]
                for field, value in expected.items():
                    self.assertIs(type(data['source_work'][field]), type(value))
                    self.assertEqual(data['source_work'][field], value, field)
                for arm, cell in data['comparators'].items():
                    want = 'inequivalent-result-work' if arm in inequivalent else 'timing-review-pending'
                    self.assertEqual(cell['classification'], want, arm)
                    self.assertIsNone(cell['target'])
                    self.assertEqual(cell['measurement'], 'not-enrolled')
                    self.assertIs(cell['accepted_win'], False)

    def test_scalar_review_refuses_changed_rust_manifest(self):
        files = ('bender/perf.ben', 'c/perf.c', 'julia/perf.jl', 'rust/src/main.rs',
                 'sbcl/perf.lisp', 'rust/Cargo.toml')
        upstream = ROOT/'bench/micro/upstream'
        with TemporaryDirectory() as directory:
            copy = Path(directory).resolve()/'upstream'
            for name in files:
                target = copy/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((upstream/name).read_bytes())
            self.assertEqual(set(review_scalar(copy)), {'userfunc_mandelbrot', 'iteration_pi_sum'})
            target = copy/'rust/Cargo.toml'
            target.write_bytes(target.read_bytes()+b'\n# changed reviewed manifest\n')
            with self.assertRaisesRegex(ValueError, 'Scalar review source drift'):
                review_scalar(copy)

    def test_matrix_work_shapes_do_not_enroll_stock_comparisons(self):
        for row, expected in (
            ('matrix_statistics', {'trials':1000, 'block_shape':[5,5], 'block_count':4}),
            ('matrix_multiply', {'matrix_shape':[1000,1000]}),
        ):
            with self.subTest(row=row):
                entry = self.rows('micro')[row]
                for field, value in expected.items():
                    self.assertIs(type(entry['source_work'][field]), type(value))
                    self.assertEqual(entry['source_work'][field], value, field)
                for arm, cell in entry['comparators'].items():
                    self.assertEqual(cell['classification'], 'inequivalent-stock-input', arm)
                    self.assertIsNone(cell['target'])
                    self.assertEqual(cell['measurement'], 'not-enrolled')
                    self.assertIs(cell['accepted_win'], False)

    def test_print_same_line_count_does_not_mean_same_bytes(self):
        entry = self.rows('micro')['print_to_file']
        work = entry['source_work']
        self.assertIs(type(work['lines']), int)
        self.assertEqual(work['lines'], 100000)
        baseline = work['baseline']
        self.assertEqual(baseline['first_line'], '1 2')
        self.assertEqual(baseline['last_line'], '100000 100001')
        self.assertEqual(baseline['expected_bytes'], 1177795)
        for arm, cell in entry['comparators'].items():
            with self.subTest(arm=arm):
                zero_based = arm in ('c', 'rust')
                want = 'inequivalent-result-work' if zero_based else 'timing-review-pending'
                self.assertEqual(cell['classification'], want)
                self.assertIs(type(cell['expected_bytes']), int)
                self.assertEqual(cell['expected_bytes'], 1177785 if zero_based else 1177795)
                self.assertIsNone(cell['target'])
                self.assertEqual(cell['measurement'], 'not-enrolled')
                self.assertIs(cell['accepted_win'], False)

    def test_matrix_io_review_refuses_changed_c_normal_source(self):
        files = ('bender/perf.ben', 'c/perf.c', 'c/randmtzig.c', 'julia/perf.jl',
                 'rust/src/main.rs', 'rust/src/util.rs', 'rust/src/direct_blas.rs',
                 'rust/Cargo.toml', 'sbcl/perf.lisp')
        upstream = ROOT/'bench/micro/upstream'
        with TemporaryDirectory() as directory:
            copy = Path(directory).resolve()/'upstream'
            for name in files:
                target = copy/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((upstream/name).read_bytes())
            self.assertEqual(set(review_matrix_io(copy)), {'matrix_statistics', 'matrix_multiply', 'print_to_file'})
            target = copy/'c/randmtzig.c'
            target.write_bytes(target.read_bytes()+b'\n/* changed reviewed normal generator */\n')
            with self.assertRaises(ValueError):
                review_matrix_io(copy)

    def test_game_exclusions_do_not_receive_thresholds(self):
        for arm in STOCK | {'sbcl-best'}:
            cell = self.cell('game', 'regex-redux', arm)
            self.assertEqual(cell['classification'], 'excluded-semantics')
            self.assertIsNone(cell['target'])
        for row, arm, classification in (
            ('binary-trees', 'julia', 'excluded-distinct-allocation'),
            ('k-nucleotide', 'c', 'excluded-rules'),
            ('mandelbrot', 'c', 'separate-fp-variant'),
            ('nbody', 'c', 'separate-fp-variant'),
            ('spectralnorm', 'c', 'separate-fp-variant'),
        ):
            with self.subTest(row=row, arm=arm):
                cell = self.cell('game', row, arm)
                self.assertEqual(cell['classification'], classification)
                self.assertIsNone(cell['target'])
        for arm in STOCK | {'sbcl-best'}:
            cell = self.cell('game', 'fasta', arm)
            self.assertEqual(cell['classification'], 'logical-work')
            self.assertIsNotNone(cell['target'])

    def test_extended_missing_and_separate_serial_ports(self):
        for row in ('spectral-norm', 'fannkuch-redux'):
            cell = self.cell('extended', row, 'sbcl')
            self.assertEqual(cell['classification'], 'missing')
            self.assertIsNone(cell['target'])
        self.assertEqual(self.cell('extended', 'spectral-norm', SERIAL)['classification'], 'inequivalent')
        self.assertEqual(self.cell('extended', 'fannkuch-redux', SERIAL)['classification'], 'separate-variant')
        for arm in STOCK:
            cell = self.cell('extended', 'coro-prime-sieve', arm)
            self.assertEqual(cell['classification'], 'inequivalent')
            self.assertIsNone(cell['target'])
        self.assertEqual(self.cell('extended', 'binarytrees', 'c')['classification'], 'matched-work')

    def test_targets_keep_strict_and_provisional_policies_separate(self):
        for panel, row in (('game','fasta'),('extended','binarytrees')):
            for arm in ('julia','sbcl'):
                self.assertEqual(self.cell(panel,row,arm)['target'],{'op':'<','ratio':'1','provisional':False})
            for arm in ('c','rust'):
                self.assertEqual(self.cell(panel,row,arm)['target'],{'op':'<=','ratio':'6/5','provisional':True})
        self.assertIsNone(self.cell('extended','spectral-norm',SERIAL)['target'])
        self.assertEqual(self.cell('extended','fannkuch-redux',SERIAL)['target']['ratio'],'1')

    def test_changed_pin_list_refused(self):
        with TemporaryDirectory() as directory:
            target = Path(directory)/'panel-reviewed-sources.sha256'
            source = ROOT/'bench/micro/extended'/target.name
            target.write_bytes(source.read_bytes()+b'# unexpected change\n')
            with self.assertRaisesRegex(ValueError,'review pin list drift'):
                extension_pins(target.parent)

    def test_reviewed_order_rejects_reorder_missing_or_duplicate(self):
        reviewed = ['first', 'second', 'third']
        check_order(reviewed.copy(), reviewed, 'test')
        for bad in (
            ['second', 'first', 'third'], ['first', 'third'],
            ['first', 'second', 'second'], ['first', 'second', 'third', 'third'],
        ):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                check_order(bad, reviewed, 'test')
        # Matching sequence equality alone does not validate a review list.
        with self.assertRaises(ValueError):
            check_order(['first', 'first'], ['first', 'first'], 'test')


if __name__ == '__main__':
    unittest.main()
