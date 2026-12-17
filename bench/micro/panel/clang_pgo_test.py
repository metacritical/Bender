"""AI-authored regression controls for the offline probe; no compilers needed."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import clang_pgo as probe
import clang_pgo_evidence as provenance
import pgo
from test_pgo import Replay


ORACLE = b'Primes up to   160000    14683\nPrimes up to    80000     7837\nPrimes up to    40000     4203\n'


class ReplayWithStdoutIdentity(Replay):
    def run(self, argv, **kwargs):
        result = super().run(argv, **kwargs)
        if '--aot' in argv and not result.stdout and not result.stderr:
            return subprocess.CompletedProcess(argv, 0, b'built fixture\n', b'')
        return result

    def observe(self, argv, cwd, env, stdin):
        result = super().observe(argv, cwd, env, stdin)
        cache = Path(env['XDG_CACHE_HOME']) / 'bender/pgo'
        for record in cache.glob('*.workload'):
            data = record.read_text()
            if ':stdout-hash' not in data:
                record.write_text(data.replace('@{', '@{:stdout-hash "fb62d75176d12526" ', 1))
        return result


class ProvenanceTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.source = self.root / 'source.ben'
        self.bender = self.root / 'bender'
        self.source.write_bytes((probe.REPO / probe.FIXTURE).read_bytes())
        (self.root / '4.out').write_bytes(ORACLE)
        with patch.object(pgo.subprocess, 'run', ReplayWithStdoutIdentity().run):
            exe, self.steps = pgo.train(SimpleNamespace(log=lambda _: None), bender=str(self.bender),
                source=self.source, out=self.root, executable='app', args=['4'], cwd=str(self.root),
                env={}, flags=['--native', '--no-jit'], verify=lambda output: output == ORACLE, smoke=True)
        self.exe = Path(exe)
        self.records = [Path(step['workload']) for step in self.steps if 'workload' in step]

    def verify(self):
        return provenance.verify(self.root, self.steps, self.source, self.bender, ['4'], ORACLE)

    def test_cleaned_executable_still_has_publication(self):
        self.assertEqual(len(self.steps), 5)
        self.assertTrue(all(step['process_ms'] >= 0 for step in self.steps))
        self.exe.unlink()
        evidence = self.verify()
        self.assertEqual(evidence.oracle, ORACLE)
        self.assertEqual(len(evidence.profiles), 2)
        self.assertIsNone(evidence.tracked_paths[self.exe])
        evidence.unchanged()

    def test_source_edit_makes_evidence_stale(self):
        self.source.write_bytes(self.source.read_bytes() + b'\n# changed\n')
        with self.assertRaisesRegex(pgo.TrainingError, 'stale PGO observation'):
            self.verify()

    def test_foreign_observation_and_path_are_refused(self):
        record = self.records[-1]
        original = record.read_text()
        record.write_text(original.replace(str(self.exe), str(self.root / 'another/app')))
        with self.assertRaisesRegex(pgo.TrainingError, 'cross-entry'):
            self.verify()
        record.write_text(original)
        extracted = self.root / 'copied.workload'
        shutil.copyfile(record, extracted)
        record.unlink()
        record.symlink_to(extracted)
        with self.assertRaisesRegex(probe.ProbeError, 'missing or foreign file'):
            self.verify()

    def test_snapshot_detects_later_mutation(self):
        evidence = self.verify()
        self.records[0].write_bytes(b'changed\n')
        with self.assertRaisesRegex(probe.ProbeError, 'changed during probe'):
            evidence.unchanged()

    def test_missing_install_log_or_observation_is_refused(self):
        install = Path(self.steps[-1]['log'])
        original = install.read_bytes()
        install.write_bytes(b'installed an untrained fallback\n')
        with self.assertRaisesRegex(probe.ProbeError, 'did not publish and install'):
            self.verify()
        install.write_bytes(original)
        self.records[0].unlink()
        with self.assertRaisesRegex(probe.ProbeError, 'missing or foreign file'):
            self.verify()

    def test_publication_must_match_remerged_payload(self):
        evidence = self.verify()

        def bad_merge(phase, argv):
            output = argv[argv.index('--out') + 1]
            output.write_bytes(b'unrelated profiles\n')

        commands = SimpleNamespace(scratch=self.root, run=bad_merge)
        with self.assertRaisesRegex(probe.ProbeError, 'differs from remerged observations'):
            probe.consume_profiles(commands, self.root, self.bender, evidence)


class LLVMTest(unittest.TestCase):
    def test_target_counts_and_consumption_witness(self):
        raw = '  native.c:nx_1:\n    Hash: 0x42\n    Counters: 2\n    Function count: 6\n'
        self.assertEqual(probe.native_count(raw, 'nx_1'), 6)
        for wrong in (raw.replace(': 6', ': 0'), raw + raw, raw.replace('native.c', 'other.c')):
            with self.assertRaises(probe.ProbeError):
                probe.native_count(wrong, 'nx_1')
        ir = '''define internal i32 @nx_1(i1 %p) !prof !20 {
  br i1 %p, label %t, label %f, !prof !21
}
!20 = !{!"function_entry_count", i64 0}
!21 = !{!"branch_weights", i32 7, i32 1}
'''
        self.assertEqual(probe.ir_profile(ir, 'nx_1'), {
            'entry': ['!{!"function_entry_count", i64 0}'],
            'branches': ['!{!"branch_weights", i32 7, i32 1}'],
        })

    def test_tool_pair_requires_matching_siblings_and_versions(self):
        cc = Path('/tools/clang')
        profile = cc.with_name('llvm-profdata')

        def command(which, argv, check):
            return subprocess.CompletedProcess(argv, 0, versions[which], b'')

        versions = {'clang-version': b'Apple clang version 21.0.0',
                    'profdata-version': b'Apple LLVM version 21.0.0'}
        runner = SimpleNamespace(run=command)
        probe.tool_pair(runner, cc, profile)
        with self.assertRaises(probe.Unsupported):
            probe.tool_pair(runner, cc, None)
        with self.assertRaises(probe.Unsupported):
            probe.tool_pair(runner, cc, Path('/somewhere/llvm-profdata'))
        versions['profdata-version'] = b'LLVM version 21.0.0'
        with self.assertRaises(probe.Unsupported):
            probe.tool_pair(runner, cc, profile)


if __name__ == '__main__':
    unittest.main()
