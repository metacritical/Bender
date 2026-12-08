# AI-authored: fail-closed GC diagnostic adapter tests (no benchmark timings).
import importlib.util
import json
import os
import subprocess
import tempfile
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('gc_pause_report', ROOT / 'bench/micro/extended/gc-pause-report.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


def sample():
    return {'pauses': 2, 'p50_ms': .003, 'p99_ms': .003, 'max_ms': .003,
            'histogram': [0, 1, 1] + [0] * 21}


class TestAdapter(unittest.TestCase):
    def test_pinned_sources_and_changed_sources(self):
        for name in m.HASHES:
            data = (m.ROOT / name / 'bender' / (name + '.ben')).read_bytes()
            generated = m.transform(name, data)
            self.assertTrue(generated.endswith(m.WRAPPER))
            self.assertEqual(generated.count(m.MARKER), 1)
            for bad in (data + b' ', data.replace(m.FOOTER, m.FOOTER * 2), data.replace(m.FOOTER, b'')):
                with self.assertRaises(ValueError): m.transform(name, bad)
        with self.assertRaises(ValueError): m.transform('unknown', b'')

    def test_valid_and_missing_duplicate_marker(self):
        payload = json.dumps(sample()).encode()
        stats, ordinary = m.split_report(b'warning\n' + m.MARKER + payload + b'\n')
        self.assertEqual(stats, sample())
        self.assertEqual(ordinary, b'warning\n')
        for data in (b'', m.MARKER + payload, (m.MARKER + payload + b'\n') * 2):
            with self.assertRaises(ValueError): m.split_report(data)

    def test_invalid_payloads(self):
        bad = []
        for key, value in [('pauses', -1), ('pauses', True), ('pauses', 1.5),
                           ('p50_ms', -1), ('p50_ms', float('nan')),
                           ('p99_ms', float('inf')), ('p99_ms', 0),
                           ('max_ms', .0031), ('histogram', [0] * 24),
                           ('histogram', [-1] + [0] * 23), ('histogram', [0] * 23)]:
            d = sample(); d[key] = value; bad.append(json.dumps(d).encode())
        bad += [b'not json', b'{}', b'{"pauses":NaN}',
                b'{"pauses":2,"pauses":2,"p50_ms":0.003,"p99_ms":0.003,"max_ms":0.003,"histogram":[0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}']
        for data in bad:
            with self.subTest(data=data), self.assertRaises((ValueError, TypeError)):
                m.validate(data)

    def test_oversized_numbers_fail_cleanly(self):
        huge = 10**400
        for key in ('pauses', 'p50_ms', 'p99_ms', 'max_ms'):
            d = sample(); d[key] = huge
            with self.subTest(key=key), self.assertRaises(ValueError):
                m.validate(json.dumps(d))
        for count in (2**53, huge):
            d = sample(); d['pauses'] = count; d['histogram'] = [count] + [0] * 23
            with self.subTest(count=count), self.assertRaises(ValueError):
                m.validate(json.dumps(d))
        with tempfile.TemporaryDirectory() as temp:
            tmp = Path(temp); child = tmp / 'fake-bender'
            d = sample(); d['max_ms'] = huge
            payload = (m.MARKER + json.dumps(d).encode() + b'\n').decode()
            child.write_text('#!/bin/sh\ncat >&2 <<\'REPORT\'\n' + payload + 'REPORT\n')
            child.chmod(0o755)
            report = tmp / 'report.json'
            proc = subprocess.run([os.sys.executable, str(Path(m.__file__)), '--bender',
                                   str(child), '--report', str(report), 'binarytrees', '10'],
                                  capture_output=True)
            self.assertEqual(proc.returncode, 1)
            self.assertIn(b'invalid child report', proc.stderr)
            self.assertNotIn(b'Traceback', proc.stderr)
            self.assertEqual(report.read_bytes(), b'')

    def test_child_failure_and_existing_report(self):
        with tempfile.TemporaryDirectory() as temp:
            tmp = Path(temp)
            child = tmp / 'fake-bender'
            child.write_text('#!/bin/sh\nprintf child-out\nprintf child-err >&2\nexit 7\n')
            child.chmod(0o755)
            report = tmp / 'report.json'
            cmd = [os.sys.executable, str(Path(m.__file__)), '--bender', str(child),
                   '--report', str(report), 'binarytrees', '10']
            proc = subprocess.run(cmd, capture_output=True)
            self.assertEqual(proc.returncode, 7)
            self.assertEqual(proc.stdout, b'child-out')
            self.assertIn(b'child-err', proc.stderr)
            self.assertEqual(report.read_bytes(), b'')
            report.write_text('user data')
            proc = subprocess.run(cmd, capture_output=True)
            self.assertEqual(proc.returncode, 1)
            self.assertEqual(report.read_text(), 'user data')
            self.assertEqual(proc.stdout, b'')

    def test_zero_and_last_bucket(self):
        d = {'pauses': 0, 'p50_ms': 0, 'p99_ms': 0, 'max_ms': 0, 'histogram': [0] * 24}
        m.validate(json.dumps(d))
        d['max_ms'] = 1
        with self.assertRaises(ValueError): m.validate(json.dumps(d))
        d.update(pauses=1, p50_ms=9000, p99_ms=9000, max_ms=9000,
                 histogram=[0] * 23 + [1])
        m.validate(json.dumps(d))
        d.update(p50_ms=.0001, p99_ms=.0001, max_ms=.0001)
        with self.assertRaises(ValueError): m.validate(json.dumps(d))


if __name__ == '__main__': unittest.main()
