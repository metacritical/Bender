"""AI-authored fail-closed runner configuration tests."""
import os
from pathlib import Path
import subprocess
import sys
import unittest

RUNNER = Path(__file__).with_name('run_p1.py')


class ConfigTest(unittest.TestCase):
    def test_profile_environment_rejected(self):
        for key in ('BENDER_PROFILE', 'BENDER_PROFILE_OUT', 'BENDER_AUTO_PGO'):
            for value in ('', '0', '1'):
                with self.subTest(key=key, value=value):
                    env = os.environ.copy()
                    for name in ('BENDER_PROFILE', 'BENDER_PROFILE_OUT', 'BENDER_AUTO_PGO'):
                        env.pop(name, None)
                    env['BENDER_NO_PROFILE'] = '1'
                    env[key] = value
                    p = subprocess.run([sys.executable, str(RUNNER), '--mode', 'bender-source',
                                        '--iterations', '1', '--samples', '1'],
                                       env=env, capture_output=True, text=True)
                    self.assertNotEqual(p.returncode, 0)
                    self.assertIn('Bender requires', p.stderr)

    def test_no_profile_required(self):
        env = os.environ.copy()
        env.pop('BENDER_NO_PROFILE', None)
        p = subprocess.run([sys.executable, str(RUNNER), '--mode', 'bender-source'],
                           env=env, capture_output=True, text=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn('Bender requires', p.stderr)


if __name__ == '__main__':
    unittest.main()
