#!/usr/bin/env python3
"""AI-authored phase-2 timing driver for runtime arms (compact arrays, pacing).

Arms are Bender checkouts (each with build/bender and build/libbender.a) plus
optional environment settings. `prepare` builds every arm's native AOT images
(the extended suite's manifest build line, and perf.ben with --native);
`run` times them in interleaved blocks whose arm order rotates per block.

Cases:
- ext/<name>: all 11 extended programs, native AOT, wall time + peak RSS,
  stdout checked against the suite oracle (exact, md5-lines or numeric).
- perf-vm/<row>, perf-aot/<row>: the 9 perf.ben rows (in-process best-of
  milliseconds reported by the program), interpreter and native AOT; the
  check values are compared with the first arm's.
- bg/<name>: Benchmarks Game cases at run.sh perf sizes (interpreter), wall
  time + peak RSS; stdout hash compared with the first arm's.

Usage:
  phase2_timing.py prepare --out DIR --arm NAME=CHECKOUT[:K=V,...] ...
  phase2_timing.py run --out DIR --blocks N [--only REGEX] --arm ...
  phase2_timing.py report --out DIR [--base NAME]
Results: DIR/runs.jsonl (one record per measurement), DIR/report.md.
"""
import argparse
import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
EXT = HERE.parent
MANIFEST = json.loads((EXT / 'manifest.json').read_text())
BG_CASES = [  # run.sh perf sizes
    ('fasta', ['fasta.ben', '700000'], None),
    ('binary-trees', ['binary-trees.ben', '16'], None),
    ('mandelbrot', ['mandelbrot.ben', '1600'], None),
    ('revcomp', ['revcomp.ben'], 'fasta'),
    ('k-nucleotide', ['k-nucleotide.ben'], 'fasta'),
    ('regex-redux', ['regex-redux.ben'], 'fasta'),
]
BASE_ENV = {'BENDER_NO_PROFILE': '1', 'LC_ALL': 'C', 'OMP_NUM_THREADS': '1',
            'VECLIB_MAXIMUM_THREADS': '1'}


def parse_arms(specs):
    arms = []
    for spec in specs:
        name, rest = spec.split('=', 1)
        checkout, _, extra = rest.partition(':')
        env = dict(kv.split('=', 1) for kv in filter(None, extra.split(',')))
        arms.append((name, Path(checkout), env))
    return arms


def arm_env(env, out, name):
    e = dict(BASE_ENV, PATH=os.environ['PATH'], HOME=os.environ.get('HOME', '/tmp'),
             TMPDIR=str(out / 'tmp'), XDG_CACHE_HOME=str(out / 'cache' / name))
    e.update(env)
    return e


def run_child(argv, cwd, env, stdin_path=None):
    """Fork/exec one child; return exit, stdout, wall seconds, peak RSS bytes."""
    with tempfile.TemporaryFile() as fo:
        fin = os.open(stdin_path or os.devnull, os.O_RDONLY)
        t0 = time.perf_counter()
        pid = os.fork()
        if pid == 0:
            try:
                os.chdir(cwd)
                os.dup2(fin, 0)
                os.dup2(fo.fileno(), 1)
                fd = os.open(os.devnull, os.O_WRONLY)
                os.dup2(fd, 2)
                os.execve(str(argv[0]), [str(a) for a in argv], env)
            finally:
                os._exit(127)
        _, status, ru = os.wait4(pid, 0)
        wall = time.perf_counter() - t0
        os.close(fin)
        fo.seek(0)
        rss = ru.ru_maxrss if sys.platform == 'darwin' else ru.ru_maxrss * 1024
        return os.waitstatus_to_exitcode(status), fo.read(), wall, rss


def ext_ok(bench, stdout):
    b = MANIFEST['benchmarks'][bench]
    want = (EXT / b['expected']['bench']).read_bytes()
    if stdout == want:
        return True
    if b['cmp'] in ('exact-or-md5-lines', 'md5-lines'):
        lines = stdout.split(b'\n')[:2]
        return b''.join(hashlib.md5(l).hexdigest().encode() + b'\n' for l in lines) == want
    if b['cmp'] == 'numeric':
        g, w = stdout.split(), want.split()
        if len(g) != len(w):
            return False
        for x, y in zip(g, w):
            try:
                if abs(float(x) - float(y)) > b.get('tol', 1e-9):
                    return False
            except ValueError:
                if x != y:
                    return False
        return True
    return False


def sh(argv, cwd, env):
    r = subprocess.run([str(a) for a in argv], cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        raise SystemExit(f'build failed: {argv}\n{r.stdout[-3000:].decode(errors="replace")}')


def prepare(a):
    out = Path(a.out).resolve()
    (out / 'tmp').mkdir(parents=True, exist_ok=True)
    for name, co, env in parse_arms(a.arm):
        e = arm_env(env, out, name)
        e['BENDER_TOOLS'] = str(co / 'tools')
        for bench in MANIFEST['benchmarks']:
            d = out / 'img' / name / bench
            d.mkdir(parents=True, exist_ok=True)
            src = EXT / bench / 'bender' / (bench + '.ben')
            sh([co / 'build/bender', '--aot', src, '--native', '--no-auto-pgo', '--no-jit', '-c',
                '-o', d / 'img'], co, e)
            sh(['cc', '-std=c99', '-O2', '-fno-fast-math', '-ffp-contract=off', '-DBENDER_AOT_NATIVE_INIT',
                '-DBENDER_NATIVE_TELEMETRY=0', f'-I{co}/build', f'-I{co}/src/include', '-iquote',
                f'{co}/src/core', f'-I{co}/src/conf', d / 'img.c', d / 'img-native/native.c',
                co / 'build/libbender.a', '-lm', '-ldl', '-lpthread', '-o', d / 'app'], co, e)
        d = out / 'img' / name / 'perf'
        d.mkdir(parents=True, exist_ok=True)
        pe = dict(e, BENDER_NATIVE_EXECUTORS='1')
        sh([co / 'build/bender', '--aot', EXT.parent / 'upstream/bender/perf.ben', '--no-auto-pgo',
            '--native', '-o', d / 'perf-native'], co, pe)
        print('prepared', name, flush=True)
    base = parse_arms(a.arm)[0]
    fasta = out / 'bg-input-400000.fa'
    code, so, _, _ = run_child([base[1] / 'build/bender', 'fasta.ben', '400000'],
                               base[1] / 'bench/benchmarksgame', arm_env(base[2], out, base[0]))
    assert code == 0
    fasta.write_bytes(so)


def cases(name, co, out):
    for bench, b in MANIFEST['benchmarks'].items():
        cwd = EXT / bench / 'data' if b.get('cwd') == 'data' else out / 'tmp'
        yield 'ext/' + bench, [out / 'img' / name / bench / 'app', *b['bench']], cwd, None
    yield 'perf-vm', [co / 'build/bender', EXT.parent / 'upstream/bender/perf.ben'], out / 'tmp', None
    yield 'perf-aot', [out / 'img' / name / 'perf' / 'perf-native'], out / 'tmp', None
    for bg, argv, stdin in BG_CASES:
        yield 'bg/' + bg, [co / 'build/bender', *argv], co / 'bench/benchmarksgame', \
            (out / 'bg-input-400000.fa') if stdin else None


def run(a):
    out = Path(a.out).resolve()
    arms = parse_arms(a.arm)
    only = re.compile(a.only) if a.only else None
    log = open(out / 'runs.jsonl', 'a')
    start = a.start_block
    for block in range(start, start + a.blocks):
        k = block % len(arms)
        order = arms[k:] + arms[:k]
        if block % 2:
            order = order[::-1]
        for name, co, env in order:
            e = arm_env(env, out, name)
            for case, argv, cwd, stdin in cases(name, co, out):
                if only and not only.search(case):
                    continue
                ce = dict(e)
                check = None
                if case.startswith('perf'):
                    check = out / 'tmp' / f'check-{name}.txt'
                    ce['BENDER_MICRO_CHECK_FILE'] = str(check)
                code, so, wall, rss = run_child(argv, cwd, ce, stdin)
                rec = dict(block=block, arm=name, case=case, exit=code, wall=wall, rss=rss,
                           sha=hashlib.sha256(so).hexdigest())
                if case.startswith('ext/'):
                    rec['ok'] = code == 0 and ext_ok(case[4:], so)
                elif case.startswith('perf'):
                    rows = re.findall(rb'^bender,([\w]+),([0-9.]+)$', so, re.M)
                    rec['rows'] = {r.decode(): float(v) for r, v in rows}
                    rec['checks'] = hashlib.sha256(b'\n'.join(
                        l for l in so.splitlines() if l.startswith(b'check,'))).hexdigest()
                    rec['ok'] = code == 0 and len(rows) == 9
                else:
                    rec['ok'] = code == 0
                log.write(json.dumps(rec) + '\n')
                log.flush()
        print('block', block, 'done', flush=True)


def report(a):
    out = Path(a.out).resolve()
    recs = [json.loads(l) for l in open(out / 'runs.jsonl')]
    arms = list(dict.fromkeys(r['arm'] for r in recs))
    base = a.base or arms[0]
    samples = {}
    bad = []
    ref = {}
    for r in recs:
        if not r['ok']:
            bad.append((r['arm'], r['case'], r['block']))
        if r['case'].startswith('perf'):
            key = 'checks'
            for row, v in r['rows'].items():
                samples.setdefault((r['case'] + '/' + row, r['arm']), {'t': [], 'rss': []})['t'].append(v / 1000.0)
        else:
            key = 'sha'
            s = samples.setdefault((r['case'], r['arm']), {'t': [], 'rss': []})
            s['t'].append(r['wall'])
            s['rss'].append(r['rss'])
        if not r['case'].startswith('ext/'):
            ref.setdefault(r['case'], r[key])
            if r[key] != ref[r['case']]:
                bad.append((r['arm'], r['case'], r['block'], 'output differs from first arm'))
    rows = sorted({c for c, _ in samples})
    lines = ['| case | ' + ' | '.join(arms) + ' |', '|---|' + '---:|' * len(arms)]
    flags = []
    for c in rows:
        b = samples.get((c, base))
        bt = statistics.median(b['t']) if b else None
        cells = []
        for arm in arms:
            s = samples.get((c, arm))
            if not s:
                cells.append('')
                continue
            t = statistics.median(s['t'])
            cell = '%.4g s (n=%d)' % (t, len(s['t']))
            if bt and arm != base:
                ratio = t / bt
                cell += ' %.3fx' % ratio
                if ratio > 1.03:
                    cell += ' **SLOWER**'
                    flags.append((c, arm, ratio))
            if s['rss']:
                cell += ', %.1f MiB' % (statistics.median(s['rss']) / 1048576)
            cells.append(cell)
        lines.append('| %s | %s |' % (c, ' | '.join(cells)))
    text = '\n'.join(lines) + '\n\nOutput/exit failures: %r\n\nRows >3%% slower than %s: %r\n' % (bad, base, flags)
    (out / 'report.md').write_text(text)
    print(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['prepare', 'run', 'report'])
    ap.add_argument('--out', required=True)
    ap.add_argument('--arm', action='append', default=[])
    ap.add_argument('--blocks', type=int, default=5)
    ap.add_argument('--start-block', type=int, default=0)
    ap.add_argument('--only')
    ap.add_argument('--base')
    a = ap.parse_args()
    {'prepare': prepare, 'run': run, 'report': report}[a.cmd](a)


if __name__ == '__main__':
    main()
