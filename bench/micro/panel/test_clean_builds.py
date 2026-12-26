"""AI-authored regression tests for the benchmark cleanup boundary."""
import json
from pathlib import Path
import tempfile
import unittest

from clean_builds import OutputBusy, clean, lock_output


class CleanBuilds(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name).resolve() / 'panel'
        self.out.mkdir()
        self.put('table.md')
        self.put('results.json').write_text(json.dumps({'suites': {
            'eight-row': {},
            'extended': {'status': {'binarytrees/bender-aot-native': 'verified',
                                    'binarytrees/c': 'verified', 'binarytrees/rust': 'verified'}},
            'apple-matrix': {},
        }}))

    def put(self, name, data=b''):
        path = self.out / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
        return path

    def test_removes_c_builds_and_preserves_receipts(self):
        magic = b'\x7fELF'
        generated = {'build/c/perf.c', 'build/bender/run/perf-native/native.c',
                     'extended/binarytrees/c/main.o', 'extended/binarytrees/bender-aot-native/img.c'}
        for name in generated:
            self.put(name)
        for name in ('build/spin', 'build/bender/run/perf', 'apple-matrix/bender-native-matrix'):
            self.put(name, magic).chmod(0o755)
            generated.add(name)
        self.put('extended/binarytrees/rust/app', magic).chmod(0o755)
        retained = ('table.md', 'results.json', 'extended/binarytrees/rust/app',
                    'build/bender/run/build.log', 'build/bender/run/cache/perf.meta',
                    'apple-matrix/inputs.f32le', 'deps/dSFMT/dSFMT.c', 'user.c')
        for name in retained[3:]:
            self.put(name, magic)
        self.assertEqual({str(x) for x in clean(self.out)}, generated)
        self.assertTrue(all((self.out / name).is_file() for name in retained))
        self.assertEqual(clean(self.out), [])

    def test_does_not_follow_symlinks(self):
        original = self.put('user.c')
        linked = self.out / 'build' / 'bender' / 'linked.c'
        linked.parent.mkdir(parents=True)
        linked.symlink_to(original)
        external = self.out.parent / 'external'
        external.mkdir()
        external_source = external / 'external.c'
        external_source.touch()
        (self.out / 'build' / 'c').symlink_to(external, target_is_directory=True)
        self.assertEqual(clean(self.out), [])
        self.assertTrue(linked.is_symlink() and original.is_file() and external_source.is_file())

    def test_requires_a_receipt_and_exclusive_output(self):
        source = self.put('build/c/perf.c')
        with lock_output(self.out), self.assertRaises(OutputBusy):
            clean(self.out)
        (self.out / 'results.json').unlink()
        with self.assertRaises(ValueError):
            clean(self.out)
        self.assertTrue(source.is_file())

    def test_cleans_standalone_ruby_native_run(self):
        self.put('results.json').write_text(json.dumps({'suites': {'ruby-native': {}}}))
        prefix = 'build/ruby-native/run-test/natalie'
        generated = self.put(f'{prefix}/work', b'\x7fELF')
        generated.chmod(0o755)
        log = self.put(f'{prefix}/work-build.log')
        self.assertEqual(clean(self.out), [Path(f'{prefix}/work')])
        self.assertTrue(log.is_file())


if __name__ == '__main__':
    unittest.main()
