"""AI-authored checks for native peer coverage and per-row isolation."""
import contextlib
import io
import json
from pathlib import Path
import runpy
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import analyze
import run


ROOT = Path(__file__).resolve().parents[3]


class NativePeerCoverage(unittest.TestCase):
    def test_extended_and_game_have_ports(self):
        extended = run.load_extended()
        manifest = json.loads((Path(extended.EXT) / 'manifest.json').read_text())
        for arm in ('natalie', 'clojurenative'):
            entries = [e for e in extended.peer_entries(manifest, ROOT) if e['lang'] == arm]
            self.assertEqual({e['benchmark'] for e in entries}, set(manifest['benchmarks']))
            for entry in entries:
                self.assertTrue(Path(entry['srcs']).is_file(), entry['id'])
        game = ROOT / 'bench/benchmarksgame'
        cases = runpy.run_path(str(game / 'compare-tuples.py'))['CASES']
        for case in cases:
            self.assertTrue((game / 'ports/ruby' / f'{case}.rb').is_file())
            self.assertTrue((game / 'ports/clojurenative' / f'{case}.jank').is_file())

    def test_late_peer_failure_withholds_one_row_without_dropping_other_rows(self):
        ctx = SimpleNamespace(smoke=False, build='/unused', spin_bin=None, peer_timeout=1)
        bad_row = analyze.ROWS[0]
        seen = {}

        def call(argv, *_args, **_kwargs):
            row = argv[-2]
            seen[row] = seen.get(row, 0) + 1
            fail = row == bad_row and seen[row] == 2
            return {'rc': -10 if fail else 0, 'stdout': f'peer,{row},1\n',
                    'stderr_tail': '', 'wall_s': 0.01, 'rss_bytes': 1024}

        with patch.object(run.measure, 'run_once', side_effect=call), contextlib.redirect_stderr(io.StringIO()):
            receipt, _ = run.run_eight_row(ctx, {'natalie': (['unused'], {})}, 3, False)
        self.assertEqual(seen[bad_row], 2)
        self.assertEqual(receipt['peer_failures']['natalie'][bad_row]['rc'], -10)
        for sample in receipt['samples']['natalie']:
            self.assertEqual(set(sample['rows']), set(analyze.ROWS) - {bad_row})


if __name__ == '__main__':
    unittest.main()
