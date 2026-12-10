#!/usr/bin/env python3
"""AI-authored offline checks for benchmark inventory and work classifications."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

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
