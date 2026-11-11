#!/usr/bin/env python3
"""AI-authored separate native-enabled matching-ABI sanitizer gates."""
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import time

repo = Path.cwd()
out = repo / 'bench/results/stop-pace-9d86194f/native-asan'
out.mkdir(exist_ok=False)
root = repo / 'build/native-stop-asan-68029ae0'
root.mkdir(exist_ok=False)
revision = '68029ae098140c03c833f418f3e80275295e9425'
archive = subprocess.Popen(['git', 'archive', revision], stdout=subprocess.PIPE)
subprocess.run(['tar', '-x', '-C', str(root)], stdin=archive.stdout, check=True)
archive.stdout.close()
assert archive.wait() == 0
base = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER', 'JANET'))}
base.update(ASAN_OPTIONS='detect_leaks=0:abort_on_error=0', BENDER_GC_VERIFY='1')
flags = ['-O1', '-g', '-fsanitize=address', '-fno-omit-frame-pointer', '-mllvm', '-asan-stack=0']
rows = []
def run(name, argv, arena='0', timeout=180):
    private = root / 'private' / name
    private.mkdir(parents=True, exist_ok=False)
    env = dict(base, BENDER_GC_ARENA=arena, XDG_CACHE_HOME=str(private / 'cache'),
               BENDER_AOT_TEST_ROOT=str(private / 'aot'))
    (private / 'cache').mkdir()
    (private / 'aot').mkdir()
    start = time.monotonic()
    with (out / (name + '.stdout')).open('wb') as stdout, (out / (name + '.stderr')).open('wb') as stderr:
        p = subprocess.Popen(argv, cwd=root, env=env, stdout=stdout, stderr=stderr, start_new_session=True)
        timed_out = False
        try:
            code = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            os.killpg(p.pid, signal.SIGKILL)
            code = p.wait()
    stderr_text = (out / (name + '.stderr')).read_text(errors='replace')
    stdout_text = (out / (name + '.stdout')).read_text(errors='replace')
    record = dict(name=name, argv=argv, exit=code, timed_out=timed_out,
                  wall_s=time.monotonic() - start, arena=arena,
                  environment={k:v for k,v in env.items() if k.startswith(('BENDER','JANET','ASAN','XDG'))},
                  ok=code == 0 and 'ERROR: AddressSanitizer' not in stderr_text + stdout_text)
    rows.append(record)
    (out / 'summary.json').write_text(json.dumps(dict(revision=revision,
        flags=flags, native_executors=True, cases=rows), indent=2) + '\n')
    print(name, code, flush=True)
    if not record['ok']:
        raise SystemExit(1)

run('build', ['make', '-j8', 'NATIVE_EXECUTORS=1', 'CFLAGS=' + ' '.join(flags),
              'LDFLAGS=-rdynamic -fsanitize=address'], timeout=300)
(out / 'artifacts.json').write_text(json.dumps({str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest()
    for p in [root / 'build/bender', root / 'build/libbender.a', root / 'src/include/bender.h',
              root / 'src/conf/benderconf.h', root / 'src/core/proc.c']}, indent=2) + '\n')
fixtures = ['proc-minor-no-candidates', 'scoped-stale-stamp', 'major-pressure', 'budget-current-blocks']
for fixture in fixtures:
    exe = root / 'build' / ('gc-' + fixture)
    run('compile-' + fixture, ['cc'] + flags + ['-DBENDER_NATIVE_EXECUTORS',
        '-Isrc/include', '-Isrc/conf', '-Isrc/core', 'test/c/test-gc-' + fixture + '.c',
        'build/libbender.a', '-lm', '-lpthread', '-ldl', '-o', str(exe)])
    for arena in ('0', '1'):
        run('gc-' + fixture + '-a' + arena, [str(exe)], arena)
for arena in ('0', '1'):
    for suite in ['p2-stop-pace', 'p2-stop-busy', 'p2-runnext-fair', 'proc-map-lifecycle', 'lane-code-cache']:
        run('smoke-' + suite + '-a' + arena,
            ['./build/bender', 'test/suite-' + suite + '.ben'], arena)
