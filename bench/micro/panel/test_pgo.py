"""AI-authored replay gate tests with deterministic compiler/launcher responses."""
from argparse import Namespace
from contextlib import redirect_stderr, redirect_stdout
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import bender_modes
from clean_builds import OutputBusy, lock_output
import measure
import pgo
import run as panel


def serialized(record, opening='@{'):
    """Fixture for the `%j` data subset used by the PGO driver."""
    fields = []
    for key, value in record.items():
        if isinstance(value, dict):
            value = serialized(value, '{')
        elif not str(value).startswith(':'):
            value = ('@' + json.dumps(value).replace(', ', ' ')
                     if isinstance(value, list) else json.dumps(value))
            if value == 'null':
                value = 'nil'
        fields.append(f':{key} {value}')
    return opening + ' '.join(fields) + '}\n'


class Replay:
    """Write the files and diagnostic lines produced by each successful phase."""

    def __init__(self, failure=None):
        self.failure = failure
        self.builds = {}
        self.observations = {}
        self.cold = []
        self.measured = []

    def run(self, argv, *, cwd=None, env=None, text=False, stdin=None, **kwargs):
        if argv[0] == 'git':
            return subprocess.CompletedProcess(argv, 0, 'fixture\n', '')
        if '--aot' in argv:
            exe = Path(argv[-1])
            source = Path(argv[2])
            assert '--native' in argv and '--no-jit' in argv
            assert env['BENDER_NO_PROFILE'] == '1' and env['BENDER_JIT'] == 'off'
            assert 'BENDER_AUTO_PGO' not in env and 'BENDER_PROFILE_OUT' not in env
            if '--no-auto-pgo' in argv:
                self.cold.append(exe)
                exe.write_text('cold')
                return subprocess.CompletedProcess(argv, 0, '', '')
            self.check_stdin(stdin)
            assert not exe.exists(), 'compiler found an old executable'
            self.builds.setdefault(exe, []).append((source, cwd, env))
            phase = len(self.builds[exe])
            exe.write_text(f'build {phase}')
            exe.chmod(0o755)
            if phase == 3:
                return self.install(argv, exe, source, env)
            return subprocess.CompletedProcess(argv, 0, b'', b'')
        return self.observe(argv, cwd, env, stdin)

    def check_stdin(self, stdin):
        assert Path(stdin.name).name == 'empty.stdin' and Path(stdin.name).is_file()
        assert stdin.read() == b''

    def observe(self, argv, cwd, env, stdin):
        self.check_stdin(stdin)
        exe, *args = argv
        exe = Path(exe)
        source, build_cwd, build_env = self.builds[exe][-1]
        assert cwd == build_cwd
        assert 'BENDER_NO_PROFILE' not in env and 'BENDER_AUTO_PGO' not in env
        assert env['XDG_CACHE_HOME'] == build_env['XDG_CACHE_HOME']
        assert env['BENDER_JIT'] == 'off'
        sample = self.observations.setdefault(exe, [])
        sample.append(args)
        phase = len(sample)
        assert phase == len(self.builds[exe]) and phase < 3
        assert exe.read_text() == f'build {phase}'
        cache = Path(env['XDG_CACHE_HOME']) / 'bender/pgo'
        cache.mkdir(parents=True, exist_ok=True)
        stdout = self.expected(cwd, args)
        if self.failure == 'bad output' and phase == 2:
            stdout = b'wrong output\n'
        if self.failure == 'missing profile' and phase == 2:
            return subprocess.CompletedProcess(argv, 0, stdout, b'')
        digest = pgo.fnv64(source.read_bytes())
        tag = pgo.fnv64(f'fnv64:{digest}'.encode())[-12:]
        name = f'{exe.name}.jdn' if phase == 1 else f'{exe.name}.jdn.run-{tag}-0.jdn'
        profile = cache / name
        profile.write_text('profile payload\n')
        missing_record = self.failure == 'missing record' and phase == 2
        if not missing_record:
            record = {'version': 1, 'source': ':auto-pgo', 'args': ' '.join(args), 'argv': args,
                      'has-stdin': False, 'binary': str(exe), 'stdout-bytes': len(stdout),
                      'path-tag': pgo.fnv64(b'path:' + os.fsencode(source))[-12:],
                      'source-hash': tag, 'replayable': True}
            if phase == 2:
                if self.failure == 'stale':
                    record['source-hash'] = 'old'
                elif self.failure == 'other source':
                    record['path-tag'] = 'other-entry'
                elif self.failure == 'other executable':
                    record['binary'] = str(exe.parent.parent / exe.name)
                elif self.failure == 'not replayable':
                    record.update(replayable=False, reason=':side-effect-file')
                elif self.failure == 'other args':
                    record['argv'] = ['different']
            (cache / f'{name}.workload').write_text(serialized(record))
        return subprocess.CompletedProcess(argv, 0, stdout, b'')

    def install(self, argv, exe, source, env):
        assert len(self.observations[exe]) == 2
        args = self.observations[exe][-1]
        joined = ' '.join(args)
        cache = Path(env['XDG_CACHE_HOME']) / 'bender/pgo'
        generation = cache / f'{exe.name}.rev-123-0'
        generation.mkdir()
        for name in ('profile.jdn', 'aggregate.jdn'):
            (generation / name).write_text('merged payload\n')
        oracle = self.expected(self.builds[exe][-1][1], args)
        if self.failure == 'oracle mismatch':
            oracle = b'different oracle\n'
        (generation / 'oracle.out').write_bytes(oracle)
        record = {'args': joined, 'has-stdin': False, 'stdin-bytes': None,
                  'profile': str(generation / 'profile.jdn'), 'oracle': str(generation / 'oracle.out')}
        if self.failure == 'foreign manifest':
            source = source.with_name('another-entry.ben')
            sources = '([' + json.dumps(str(source)) + ' "fnv64:0"])'
        else:
            sources = '([' + json.dumps(str(source)) + ' "fnv64:' + pgo.fnv64(source.read_bytes()) + '"])'
        stamp = '{:schema 1 :compiler "fixture:1" :target "fixture"}'
        manifest = (f'{{:version 3 :schema 1 :stamp {stamp} :sources {sources} '
                    f':aggregate {json.dumps(str(generation / "aggregate.jdn"))} '
                    f':workloads @[{serialized(record, "{").strip()}]}}\n')
        if self.failure != 'no manifest':
            (cache / f'{exe.name}.meta').write_text(manifest)
        stderr = '\n'.join((
            'bender --aot: --pgo-auto merging 2 auto profiles over 1 workloads',
            f'bender --aot: --pgo-auto workload 0 runs=2 argv="{joined}"',
            'bender --aot: --pgo-auto published 1 gateable workloads',
            f'bender --aot: pgo parity ok, installed {exe}',
        )).encode()
        if self.failure == 'fallback':
            return subprocess.CompletedProcess(argv, 0, b'built cold fallback\n', b'')
        if self.failure == 'missing executable':
            exe.unlink()
        return subprocess.CompletedProcess(argv, 0, b'', stderr)

    def expected(self, cwd, args):
        return (Path(cwd) / ('-'.join(args) + '.out')).read_bytes()

    def measure(self, argv, env, spin, cwd, timeout):
        exe = Path(argv[0])
        if exe not in self.cold:
            assert exe.read_text() == 'build 3', 'measured a collection image'
            assert len(self.observations[exe]) == 2
            assert env['XDG_CACHE_HOME'] == self.builds[exe][-1][2]['XDG_CACHE_HOME']
        assert env['BENDER_NO_PROFILE'] == '1' and env['BENDER_JIT'] == 'off'
        self.measured.append(argv)
        stdout = self.expected(cwd, argv[1:]).decode()
        if self.failure == 'timed output' and exe not in self.cold and argv[-1] == 'bench':
            stdout = 'wrong output'
        return dict(rc=0, stdout=stdout, wall_s=0.1, rss_bytes=1024, stderr_tail='')


class PanelPGO(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.suite = panel.load_extended()
        self.ext = self.root / 'extended entries'
        self.ext.mkdir()
        bender = self.root / 'build/bender'
        bender.parent.mkdir()
        bender.touch()
        self.man = {'vars': {'hl': '/nonexistent'}, 'benchmarks': {}, 'entries': []}

    def add_entry(self, name, comparator='exact'):
        src = self.ext / name / 'bender'
        src.mkdir(parents=True)
        (src / 'program.ben').write_text('(print "same source in every entry")\n')
        data = src.parent / 'data with spaces'
        data.mkdir()
        output = '1.23' if comparator == 'numeric' else name
        for size in ('check', 'bench'):
            (data / f'fixture-{size}.out').write_bytes((output + '\n').encode('utf-8'))
        self.man['benchmarks'][name] = {
            'check': ['fixture', 'check'], 'bench': ['fixture', 'bench'], 'cmp': comparator,
            'expected': {size: str(data / f'fixture-{size}.out') for size in ('check', 'bench')},
        }
        self.man['entries'].append({
            'benchmark': name, 'lang': 'bender', 'status': 'fixture', 'env': {},
            'cwd': str(data), 'src_dir': f'{name}/bender', 'srcs': '{src}/program.ben',
            'build': ['unused emit command', 'unused link command'],
        })

    def panel(self, replay, *, smoke=False, explicit=True):
        (self.ext / 'manifest.json').write_text(json.dumps(self.man))
        out = self.root / 'out'
        out.mkdir(exist_ok=True)
        (out / 'build').mkdir(exist_ok=True)
        (out / 'build/spin').touch()
        args = Namespace(blocks=1, smoke=smoke, no_build_bender=True, include_mt=False,
                         build_hl=False, suites='extended', langs='explicit' if explicit else None)
        with patch.object(panel, 'REPO', str(self.root)), patch.object(panel, 'load_extended', return_value=self.suite), \
                patch.object(panel, 'host_info', return_value={'platform': 'fixture'}), \
                patch.object(self.suite, 'EXT', str(self.ext)), patch.object(pgo.subprocess, 'run', replay.run), \
                patch.object(measure, 'run_once', replay.measure), \
                redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()), \
                patch.dict(os.environ, {'XDG_CACHE_HOME': '/foreign/cache', 'BENDER_AUTO_PGO': '1',
                                        'BENDER_PROFILE_OUT': '/foreign/profile', 'BENDER_NO_PROFILE': '1'}):
            code = panel.run_panel(args, str(out), [bender_modes.COLD_NATIVE, bender_modes.PGO])
        packet = json.loads((out / 'results.json').read_text())['suites']['extended']
        return code, packet

    def test_two_entries_and_rerun_use_distinct_caches(self):
        self.add_entry('first')
        self.add_entry('second', 'numeric')
        caches = set()
        for smoke in (True, False):
            replay = Replay()
            code, packet = self.panel(replay, smoke=smoke)
            self.assertEqual(code, 0, packet['status'])
            self.assertEqual(packet['failed_pgo'], [])
            self.assertEqual(len(packet['median_ms']), 4)
            self.assertEqual(len(replay.cold), 2)
            for report in packet['pgo_training'].values():
                steps = report['steps']
                self.assertEqual([step['phase'] for step in steps],
                                 ['build-1', 'observe-1', 'build-2', 'observe-2', 'build-3'])
                self.assertTrue(Path(steps[-1]['verified_manifest']).is_file())
                self.assertEqual(steps[1]['argv'], report['run']['argv'])
                self.assertEqual(steps[1]['env']['BENDER_AUTO_PGO_MIN_CALLS'], '0' if smoke else None)
                self.assertEqual(report['size'], 'check' if smoke else 'bench')
                cache = report['run']['env']['XDG_CACHE_HOME']
                self.assertNotIn(cache, caches)
                caches.add(cache)
        self.assertEqual(len(caches), 4)

    def test_bad_evidence_stops_before_third_build_and_timing(self):
        self.add_entry('only')
        reasons = {
            'missing profile': 'exactly one new profile', 'missing record': 'incomplete',
            'stale': 'stale PGO observation', 'other source': 'cross-entry',
            'other executable': 'cross-entry', 'not replayable': 'not replayable',
            'other args': 'does not describe', 'bad output': 'wrong or inconsistent output',
        }
        for condition, reason in reasons.items():
            with self.subTest(condition=condition):
                replay = Replay(condition)
                code, packet = self.panel(replay, smoke=True)
                self.assertEqual(code, 1)
                row = f'only/{bender_modes.PGO}'
                self.assertIn(reason, packet['status'][row])
                self.assertNotIn(row, packet['results'])
                self.assertNotIn(row, packet['median_ms'])
                self.assertEqual([len(builds) for builds in replay.builds.values()], [2])
                self.assertTrue(all(Path(argv[0]) in replay.cold for argv in replay.measured))

    def test_bad_install_is_never_timed(self):
        self.add_entry('only')
        for condition in ('no manifest', 'foreign manifest', 'fallback', 'missing executable', 'oracle mismatch'):
            with self.subTest(condition=condition):
                replay = Replay(condition)
                code, packet = self.panel(replay, smoke=True)
                self.assertEqual(code, 1)
                self.assertEqual(packet['pgo_training'], {})
                self.assertEqual([len(builds) for builds in replay.builds.values()], [3])
                self.assertTrue(all(Path(argv[0]) in replay.cold for argv in replay.measured))

    def test_timed_mismatch_fails_and_withholds_median(self):
        self.add_entry('only')
        code, packet = self.panel(Replay('timed output'))
        self.assertEqual(code, 1)
        row = f'only/{bender_modes.PGO}'
        self.assertEqual(packet['failed_pgo'], [row])
        self.assertTrue(packet['results'][row]['warmup_ok'])
        self.assertNotIn(row, packet['median_ms'])

    def test_extended_training_requires_explicit_selection(self):
        self.add_entry('only')
        replay = Replay()
        code, packet = self.panel(replay, explicit=False)
        self.assertEqual(code, 0)
        self.assertNotIn(bender_modes.PGO, packet['columns'])
        self.assertEqual(replay.builds, {})

    def test_numeric_nonfinite_output_is_rejected(self):
        self.add_entry('numeric', comparator='numeric')
        entry = self.man['entries'][0]
        self.assertFalse(self.suite.verify(self.man, entry, 'check', 'nan\n'))

    def test_stock_manifest_has_one_pgo_entry_per_bender_source(self):
        man = json.loads((Path(self.suite.EXT) / 'manifest.json').read_text())
        expected = {e['benchmark'] for e in man['entries'] if e['lang'] == 'bender'}
        self.assertEqual(len(expected), 11)
        self.suite.expand_bender(man)
        pgo_entries = [e['benchmark'] for e in man['entries'] if e['lang'] == bender_modes.PGO]
        self.assertCountEqual(pgo_entries, expected)


class LivePrerequisites(unittest.TestCase):
    def test_output_lock_fails_closed_without_flock(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(sys.modules, {'fcntl': None}):
            with self.assertRaisesRegex(OutputBusy, r'POSIX fcntl\.flock'), lock_output(tmp):
                self.fail('entered the output directory without a lock')
            self.assertFalse((Path(tmp) / '.panel.lock').exists())

    def test_measurement_requires_wait4_before_launch(self):
        with patch.object(measure, 'os', object()), patch.object(measure, 'spin') as spin:
            with self.assertRaisesRegex(OSError, 'POSIX wait4'):
                measure.run_once(['unused'], {}, None)
            spin.assert_not_called()


if __name__ == '__main__':
    unittest.main()
