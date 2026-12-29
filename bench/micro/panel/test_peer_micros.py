"""AI-authored checks for native peer coverage and per-row isolation."""
import contextlib
import io
import importlib.util
import json
from pathlib import Path
import runpy
import tempfile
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

    def test_game_retains_peer_failure_without_scoring_prior_launches(self):
        runner = ROOT / 'bench/benchmarksgame/compare-languages.py'
        spec = importlib.util.spec_from_file_location('native_game_test', runner)
        game = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(game)
        arms, cases = ['bender-loop-jit', 'natalie'], ['binary-trees']
        args = SimpleNamespace(resume=False, skip_config=None, size='small', pairs=2,
                               per_language_timeout=1, skip_quiet_check=True)
        oracle, digest = game.ref(cases[0], args.size)
        seen = 0

        def launch(stem, argv, *_args, **_kwargs):
            nonlocal seen
            fail = argv[0] == 'natalie' and seen == 1
            if argv[0] == 'natalie':
                seen += 1
            stem.parent.mkdir(parents=True, exist_ok=True)
            stem.with_suffix('.stdout').write_bytes(oracle.read_bytes())
            return {'status': -10 if fail else 0, 'stdout_sha256': digest}

        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            manifest = {'arms': arms, 'programs': cases, 'files': {}, 'measurement': None,
                        'toolchains': {arm: {'path': arm} for arm in arms},
                        'natalie_builds': {cases[0]: {'ok': True}}}
            (out / 'manifest.json').write_text(json.dumps(manifest))
            with (patch.object(game, 'command', side_effect=lambda _r, _m, _c, arm, _s: ([arm], {})),
                  patch.object(game, 'PairSampler') as sampler,
                  # The synthetic launches have no host load. Windows Python
                  # also lacks this POSIX API. Leave real measurements alone.
                  patch.object(game.os, 'getloadavg', create=True, return_value=(0., 0., 0.)),
                  patch.object(game.t, 'run', side_effect=launch),
                  contextlib.redirect_stdout(io.StringIO())):
                sampler.return_value.finish.return_value = []
                game.measure(out, args, arms, cases)
            record = json.loads((out / 'results.json').read_text())[cases[0]]
        self.assertEqual(seen, 2)
        self.assertEqual([row['arm'] for row in record['runs']], ['bender-loop-jit'] * 3)
        self.assertEqual(record['failures']['natalie']['status'], -10)


if __name__ == '__main__':
    unittest.main()
