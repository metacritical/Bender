#!/usr/bin/env python3
"""AI-authored cheap runner contracts: no compiler or VM workloads."""
import importlib.util
import os
import shlex
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

PATH = Path(__file__).with_name('native-pure-fallback-runner.py')
spec = importlib.util.spec_from_file_location('pure_runner', PATH)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class RunnerContract(unittest.TestCase):
    def test_clean_presence_and_scoped_modes(self):
        controls = ('PREEXISTING', 'AGED', 'TOPLEVEL', 'STRICT_PROFILE', 'COLD_STRICT_PROFILE',
                    'BENDER_GC_SCOPED_FULLROOTS', 'BENDER_GC_SCOPED_MODE', 'BENDER_NO_PROFILE',
                    'CPATH', 'C_INCLUDE_PATH', 'CPLUS_INCLUDE_PATH', 'LIBRARY_PATH',
                    'SDKROOT', 'MACOSX_DEPLOYMENT_TARGET', 'CPPFLAGS', 'CFLAGS', 'LDFLAGS')
        prior = os.environ.copy()
        try:
            os.environ.update(dict.fromkeys(controls, '0'))
            with tempfile.TemporaryDirectory() as folder:
                env = runner.clean_environment(Path(folder))
                self.assertTrue(all(key not in env for key in controls))
                for key in ('XDG_CACHE_HOME', 'BENDER_AOT_TEST_ROOT', 'TMPDIR'):
                    self.assertTrue(Path(env[key]).is_dir())
        finally:
            os.environ.clear()
            os.environ.update(prior)
        self.assertEqual(len(runner.OWNED_CASES), 7)
        self.assertEqual(len({name for name, _ in runner.OWNED_CASES}), 7)
        for name, env in runner.OWNED_CASES:
            self.assertNotIn('BENDER_GC_SCOPED_MODE', env)
            self.assertEqual(env.get('BENDER_GC_SCOPED_FULLROOTS'),
                             '0' if name.startswith('narrow') else None)
            self.assertEqual(env.get('PREEXISTING'), '1' if 'preexisting' in name else None)
            self.assertEqual(env.get('AGED'), '1' if name.endswith('aged') else None)
            self.assertEqual(env.get('TOPLEVEL'), '1' if name.endswith('top') else None)

    def test_stale_source_refused_before_fixture_execution(self):
        # Tiny synthetic source only: no build, VM, or historical malformed input.
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ('src/core', 'src/include', 'build/c'):
                (root / name).mkdir(parents=True)
            core = root / 'src/core/vm.c'
            core.write_text('int current_source;\n')
            config = root / 'config.h'
            config.write_text('/* test config */\n')
            (root / 'src/include/bender.h').write_text('#include "benderconf.h"\n')
            (root / 'build/bender.h').write_text(config.read_text() + '\n')
            source = root / 'build/c/bender.c'
            source.write_text('/* Amalgamated */\n#line 0 "src/core/vm.c"\n'
                              + core.read_text() + 'static const unsigned char bender_core_image_bytes[] = {};\n')
            boot = root / 'src/boot/boot.ben'
            boot.parent.mkdir(parents=True)
            boot.write_text('(each header ["sample.h"] nil)')
            with mock.patch.object(runner, 'ROOT', root), mock.patch.object(
                    runner, 'source_sections', return_value=['src/core/vm.c']):
                runner.verify_source(source, config)
                source.write_text(source.read_text().replace('int current_source;', 'int stale_source;'))
                argv = [str(PATH), '--cc', sys.executable, '--config', str(config),
                        '--out', str(root / 'out')]
                with mock.patch.object(sys, 'argv', argv), mock.patch.object(
                        runner, 'input_hashes', return_value={}), mock.patch.object(runner, 'run') as run:
                    with self.assertRaisesRegex(ValueError, 'stale or mismatched amalgamation'):
                        runner.main()
                    self.assertEqual([call.args[1] for call in run.call_args_list], ['configured-source'])
                    self.assertFalse((root / 'out/off-abi.c').exists())
                    self.assertFalse((root / 'out/off-runtime.o').exists())

    def test_actual_entrypoint_propagates_subordinate_failure(self):
        # A failed first subordinate must stop the real runner before ANY build.
        # Neither script compiles/runs fixtures; exit77 is deliberately not skip.
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for status in (37, 77):
                fake_make = root / ('fail-' + str(status) + '.py')
                fake_make.write_text('import sys\nsys.exit(' + str(status) + ')\n')
                out = root / ('out-' + str(status))
                command = [sys.executable, str(PATH), '--out', str(out),
                           '--make', shlex.join([sys.executable, str(fake_make)])]
                completed = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                self.assertEqual(completed.returncode, status, completed.stderr.decode())
                self.assertFalse((out / 'off-abi.c').exists())
                self.assertFalse((out / 'off-runtime.o').exists())


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Python assertions required; remove -O/PYTHONOPTIMIZE')
    unittest.main()
