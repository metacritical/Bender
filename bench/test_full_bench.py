"""AI-authored catalog and reducer tests; no benchmarking toolchains are invoked."""
import contextlib
import io
import json
from threading import Barrier
import subprocess
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import bench_all
import optimized_report
import full_catalog as catalog
from full_report import reduce_cell, write
from stalin import suite
from stalin import takr


class FullBench(unittest.TestCase):
    def test_retry_never_replaces_an_accepted_series(self):
        good = dict(suite='game', workload='nbody', arm='optimized-c', port='True', status='accepted', median_ms='5')
        missing = dict(good, workload='revcomp', status='failed', median_ms='')
        rows = [good, missing]
        optimized_report.fill_missing(rows, [dict(good, median_ms='1'), dict(good, workload='revcomp')])
        self.assertEqual([r['median_ms'] for r in rows], ['5', '5'])

    def test_optimized_report_keeps_peers_and_rejects_incomplete_samples(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            baseline, candidate = root/'old', root/'new'
            mode = optimized_report.NATIVE
            header = 'suite,workload,arm,port,status,median_ms,samples_ms\n'
            peer = 'game,nbody,rust,True,accepted,7,6;8\n'
            for folder, arms in [(baseline, [mode, 'rust']), (candidate, [mode])]:
                folder.mkdir()
                policy = dict(arms=arms, blocks=2, jobs=1, wpo=folder == candidate,
                              backend='c', shared_pgo=True, profile='production', jit=False)
                (folder/'configuration.json').write_text(json.dumps(policy))
                (folder/'results.csv').write_text(header + f'game,nbody,{mode},True,accepted,4,3;5\n'
                                                 + (peer if folder == baseline else ''))
            optimized_report.compare(baseline, {'c': candidate}, root/'merged')
            merged = (root/'merged/results.csv').read_text()
            self.assertIn(peer, merged)
            self.assertIn('optimized-c', merged)
            (candidate/'results.csv').write_text(header + f'game,nbody,{mode},True,accepted,4,4\n')
            with self.assertRaisesRegex(ValueError, 'invalid timing'):
                optimized_report.compare(baseline, {'c': candidate}, root/'bad')

    def test_optimized_is_serial_and_bender_only(self):
        for backend in ('c', 'direct'):
            with (tempfile.TemporaryDirectory() as tmp, patch.object(bench_all, 'run', return_value=0) as run,
                  patch('sys.argv', ['bench', '--out', tmp + '/results', '--optimized', backend,
                                     '--deep', '--oracle', __file__])):
                self.assertEqual(bench_all.main(), 0)
                opts, _, entries = run.call_args.args
                self.assertEqual((opts.jobs, opts.blocks, len(entries)), (1, 5, 80))
                self.assertEqual(opts.arms, ['bender-aot-native'])
                flags = bench_all.optimized_build.settings(backend)
                for name in ('INDUCTION', 'MACHINE_RANGES', 'MACHINE_RECOVERY_COPIES',
                             'SCALAR', 'TABLE_HIT', 'SLICE_HIT'):
                    self.assertEqual(flags['BENDER_WPO_' + name], '1')
        for bad in (['--arms', 'rust'], ['--wpo'], ['--deep']):
            with patch('sys.argv', ['bench', '--optimized', 'c', *bad]), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit):
                    bench_all.main()

    def test_optimized_refuses_untrained_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            def stub(cmd, **kwargs):
                if '--production' in cmd:
                    Path(cmd[-1]).write_bytes(b'test')
                return subprocess.CompletedProcess(cmd, 0, b'', b'')
            with patch('subprocess.run', side_effect=stub):
                with self.assertRaisesRegex(RuntimeError, 'no matching profile'):
                    bench_all.optimized_build.build('c', path/'build/bender', __file__, path/'app', '')
            def rejected(cmd, **kwargs):
                result = stub(cmd, **kwargs)
                if '--production' in cmd:
                    result.stderr = b'WPO feedback rejected profile: non-replayable workload'
                return result
            with patch('subprocess.run', side_effect=rejected):
                bench_all.optimized_build.build('c', path/'build/bender', __file__, path/'stdin-app', __file__)
                info = json.loads((path/'stdin-app.optimization/build.json').read_text())
                self.assertFalse(info['profile_accepted'])
                self.assertEqual(info['ranking'], 'static: stdin profile rejected')

    def test_extended_sources_are_present(self):
        # Include module files that can be missed by broad ignore patterns.
        # AI-authored by OpenAI GPT-6.3 Astra.
        root = Path(__file__).resolve().parent / 'micro' / 'extended'
        entries = json.loads((root / 'manifest.json').read_text())['entries']
        files = [root / entry['src_dir'] / name for entry in entries for name in entry['files']]
        self.assertIn(root / 'lru/go/go.mod', files)
        self.assertEqual([str(f.relative_to(root)) for f in files if not f.is_file()], [])

    def test_game_batches_isolate_builds_and_retain_failures(self):
        barrier = Barrier(2, timeout=5)
        opts = SimpleNamespace(jobs=2, timeout=30, blocks=1)
        failures = {}

        def invoke(label, command, log, errors, env):
            case = command[command.index('--programs') + 1]
            self.assertEqual(log.parent.name, case)
            self.assertEqual((log.parent / 'input.400000.fa').read_bytes(), b'test')
            if label.startswith('game-build'):
                barrier.wait()
                if case == 'nbody':
                    errors[label] = 'fixture failure'
                    return False
            else:
                (log.parent / 'results.json').write_text(json.dumps({case: {'runs': []}}))
            return True

        with (tempfile.TemporaryDirectory() as tmp, patch.object(bench_all, 'invoke', invoke),
              patch.dict(bench_all.SUITES, game=('nbody', 'fasta'))):
            out = Path(tmp)
            (out / 'input.400000.fa').write_bytes(b'test')
            bench_all.game_batches(out, ['c'], opts, {}, failures)
            self.assertEqual(json.loads((out / 'results.json').read_text()), {'fasta': {'runs': []}})
            self.assertEqual(failures, {'game-build/nbody': 'fixture failure'})

    def test_stalin_parallel_checkpoint_order(self):
        barrier = Barrier(2, timeout=5)

        def case(name, *_):
            barrier.wait()
            return {'c': {'name': name}}

        with (tempfile.TemporaryDirectory() as tmp, patch.object(suite, 'CASES', ('tak', 'takr')),
              patch.object(suite, 'run_case', case), contextlib.redirect_stdout(io.StringIO())):
            root = Path(tmp)
            receipt = suite.run(root, root / 'out', ['c'], 1, 60, {}, 2)
            self.assertEqual(list(receipt['results']), ['tak', 'takr'])
            self.assertEqual(receipt, json.loads((root / 'out/results.json').read_text()))

    def test_daily_deep_and_wpo(self):
        for flags, modes, cases, blocks in [([], 9, 8, 3), (['--deep'], 25, 80, 5)]:
            with (tempfile.TemporaryDirectory() as tmp, patch.object(bench_all, 'run', return_value=0) as run,
                  patch('sys.argv', ['bench', '--out', tmp + '/result', '--wpo', *flags])):
                self.assertEqual(bench_all.main(), 0)
                opts, _, entries = run.call_args.args
                self.assertTrue(opts.wpo)
                self.assertEqual((len(opts.arms), len(entries), opts.blocks), (modes, modes * cases, blocks))
                if not flags:
                    self.assertTrue(all(e['port'] for e in entries))
                    self.assertEqual(opts.arms, ['bender-aot-native', 'c', 'rust', 'julia', 'go',
                                                 'sbcl', 'chez', 'zig', 'luajit'])
        with patch.dict('os.environ', {'BENDER_WPO_PGO': '1', 'BENDER_WPO_DIRECT': '1'}):
            self.assertNotIn('BENDER_WPO_DIRECT', bench_all.compiler_env(False))
            env = bench_all.compiler_env(True)
            self.assertNotIn('BENDER_WPO_PGO', env)
            self.assertEqual(sum(k.startswith('BENDER_WPO_') for k in env), 7)

    def test_chez_lookup_and_version_use_the_selected_executable(self):
        langs = catalog.langs
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name).resolve()
        ctx = langs.Ctx(catalog.ROOT, str(root), lambda _msg: None)
        tools = root / 'tools with spaces'
        default = str(tools / 'chezscheme')
        custom = str(tools / 'custom-chez')
        paths = {'chezscheme': default, 'custom-chez': custom, custom: custom}
        with (patch.dict('os.environ', {}, clear=True),
              patch('shutil.which', side_effect=paths.get) as which):
            cmd, _ = langs.b_chez(ctx)
            self.assertEqual(cmd[0], default)
            self.assertEqual([call.args[0] for call in which.call_args_list], ['chez', 'chezscheme'])
            with patch.dict('os.environ', {'CHEZ_BIN': 'custom-chez'}):
                cmd, _ = langs.b_chez(ctx)
                self.assertEqual(cmd[0], custom)
                (root / 'tak.sc').write_text('(display 7)\n')
                self.assertEqual(suite.prepare('tak', 'chez', root, root, {}, []),
                                 [cmd[0], '--script', root / 'app.ss'])
            with patch('subprocess.run', return_value=SimpleNamespace(stdout='10.4.1\n', stderr='')) as run:
                self.assertEqual(langs.version('chez', ctx.repo, cmd), '10.4.1')
                run.assert_called_once_with([cmd[0], '--version'], capture_output=True, text=True)
            with patch.dict('os.environ', {'CHEZ_BIN': 'missing-chez'}):
                with self.assertRaisesRegex(langs.Skip, 'missing-chez unavailable'):
                    langs.b_chez(ctx)

    def test_one_extended_table_preserves_suite_keys(self):
        arms = ['c', 'natalie', 'clojurenative']
        entries = [dict(suite=s, workload=w, arm=a, port=False)
                   for s, w in [('extended', 'nbody'), ('ruby-native', 'hello')] for a in arms]
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            write(out, entries, arms, {}, {}, {}, 5, {})
            report = (out / 'README.md').read_text(encoding='utf-8')
            self.assertEqual(report.count('| Workload |'), 1)
            for text in ('| hello |', '| nbody |', 'Natalie AOT', 'ClojureNative'):
                self.assertIn(text, report)
            self.assertIn('ruby-native,hello,natalie', (out / 'results.csv').read_text())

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
        self.assertTrue(catalog.available('stalin', 'takr', 'bender-aot-native'))
        self.assertTrue(catalog.available('stalin', 'gold2', 'bender-loop-jit'))
        self.assertTrue(catalog.available('stalin', 'integ', 'sbcl'))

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
            table = (out / 'README.md').read_text(encoding='utf-8')
            csv = (out / 'results.csv').read_text()
        self.assertIn('| hello | — | — |', table)
        self.assertEqual(len(csv.splitlines()), 11)
        self.assertIn('ruby-native,fib-12,stalin,False,no port', csv)

    def test_runner_orders_suites_and_never_runs_globally_missing_arms(self):
        opts = SimpleNamespace(suites=list(catalog.SUITES), arms=['c', 'stalin'], deep=True, wpo=False, jobs=1,
                               blocks=2, timeout=60, no_build_bender=True,
                               stalin_source=Path('/unused'), require_complete=False)
        entries = catalog.inventory(opts.arms, opts.suites)
        invocations = []

        def invoked(label, command, log, failures, env):
            self.assertNotIn('--skip-matrix', command)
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

    def test_takr_generator_preserves_distinct_targets(self):
        source = '\n'.join(
            f'(define (tak{i} x y z) (cond ((not (< y x)) z) '
            f'(else (tak{(i + 1) % 100} (tak{i} (- x 1) y z) (tak99 (- y 1) z x) (tak0 (- z 1) x y)))))'
            for i in range(100)
        ) + '\n(do ((i 0 (+ i 1))) ((= i 1000)) (write (tak0 18 12 6)) (newline))'
        graph = takr.call_graph(source)
        self.assertEqual(graph[0], (1, 0, 99, 0))
        self.assertEqual(graph[99], (0, 99, 99, 0))
        self.assertEqual(sum(line.startswith('(defn tak') for line in takr.bender_source(graph)), 100)
        self.assertIn('    return tak0(a, b, c);', '\n'.join(takr.c_source(graph)))
        with self.assertRaisesRegex(ValueError, 'invalid TAKR call graph'):
            takr.call_graph(source.replace('(tak99 (- y 1)', '(tak100 (- y 1)', 1))
        with self.assertRaisesRegex(ValueError, 'unsupported TAKR driver'):
            takr.call_graph(source.replace('(= i 1000)', '(= i 1)'))

    def test_gold_numeric_oracle_rejects_invalid_or_wrong_results(self):
        self.assertIsNone(suite.finite_number(b'nan\n'))
        self.assertIsNone(suite.finite_number(b'1.0\n2.0\n'))
        self.assertEqual(suite.finite_number(b'6.050001e6\n'), 6050001.0)
        expected = (6050001.0, {})
        self.assertTrue(suite.matches('gold', {'numeric_stdout': 6050001.00001, 'files': {}}, expected))
        self.assertFalse(suite.matches('gold', {'numeric_stdout': 6050000.5, 'files': {}}, expected))
        self.assertFalse(suite.matches('gold2', {'numeric_stdout': None, 'files': {}}, expected))


if __name__ == '__main__':
    unittest.main()
