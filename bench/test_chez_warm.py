"""AI-authored real Chez output and warm-panel smoke checks."""
import json
import math
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from full_catalog import ROOT, SUITES, langs


class ChezWarm(unittest.TestCase):
    def test_oracles_and_panel_protocol(self):
        rows = SUITES['eight-row']
        with TemporaryDirectory() as tmp:
            out = Path(tmp)
            ctx = langs.Ctx(ROOT, out, self.fail)
            command, _ = langs.b_chez(ctx)
            checked = subprocess.run([*command, '--check'], cwd=ROOT, capture_output=True, text=True,
                                     timeout=120)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            self.assertEqual(checked.stdout.splitlines(), [f'chez-check,{name},ok' for name in rows])

            panel = subprocess.run([ROOT / 'bench/micro/bench-all', '--suites', 'eight-row',
                                    '--langs', 'chez', '--smoke', '--no-build-bender', '--out', out],
                                   cwd=ROOT, env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'),
                                   capture_output=True, text=True, timeout=120)
            self.assertEqual(panel.returncode, 0, panel.stdout + panel.stderr)
            receipt = json.loads((out / 'results.json').read_text())
            self.assertTrue(receipt['smoke'])
            self.assertEqual(receipt['status']['chez'], 'built')
            self.assertEqual(receipt['commands']['chez'], command)
            self.assertTrue(receipt['versions']['chez'])
            suite = receipt['suites']['eight-row']
            self.assertEqual(suite['order'], ['chez'])
            sample, = suite['samples']['chez']
            self.assertEqual((sample['block'], sample['rc']), (0, 0))
            self.assertEqual(tuple(sample['rows']), rows)
            self.assertTrue(all(math.isfinite(ms) and ms > 0 for ms in sample['rows'].values()))


if __name__ == '__main__':
    unittest.main()
