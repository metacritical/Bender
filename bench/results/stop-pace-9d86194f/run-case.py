#!/usr/bin/env python3
"""AI-authored bounded evidence runner; no retries or source mutation."""
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

name, arena, *argv = sys.argv[1:]
root = Path.cwd()
out = root / 'bench/results/stop-pace-9d86194f'
record_path = out / (name + '.json')
assert not record_path.exists(), record_path
private = root / 'build' / 'stop-pace-private' / name
private.mkdir(parents=True, exist_ok=False)
env = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER', 'JANET'))}
env.update(BENDER_GC_VERIFY='1', BENDER_GC_ARENA=arena,
           ASAN_OPTIONS='detect_leaks=0:abort_on_error=0',
           XDG_CACHE_HOME=str(private / 'cache'),
           BENDER_AOT_TEST_ROOT=str(private / 'aot'))
for key in ('XDG_CACHE_HOME', 'BENDER_AOT_TEST_ROOT'):
    Path(env[key]).mkdir()
record = dict(argv=argv, environment={k: v for k, v in env.items()
    if k.startswith(('BENDER', 'JANET', 'ASAN', 'XDG')) or k in ('PATH', 'HOME', 'TMPDIR')}, revision=subprocess.check_output(
    ['git', 'rev-parse', 'HEAD'], text=True).strip(),
    diff=subprocess.check_output(['git', 'diff'], text=True),
    sha256={p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
            for p in ['build/bender', 'build/libbender.a', 'src/core/proc.c',
                      'src/core/ev.c', 'test/suite-p2-stop-pace.ben']})
record['argv_file_sha256'] = {p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
    for p in argv if Path(p).is_file()}
start = time.monotonic()
with (out / (name + '.stdout')).open('wb') as stdout, (out / (name + '.stderr')).open('wb') as stderr:
    proc = subprocess.Popen(argv, env=env, stdout=stdout, stderr=stderr, start_new_session=True)
    try:
        code = proc.wait(timeout=180)
        record['timed_out'] = False
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        code = proc.wait()
        record['timed_out'] = True
record.update(exit=code, wall_s=time.monotonic() - start)
record_path.write_text(json.dumps(record, indent=2) + '\n')
print(name, 'exit', code, 'seconds', record['wall_s'])
sys.exit(code)
