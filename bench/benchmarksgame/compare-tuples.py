#!/usr/bin/env python3
"""AI-authored sequential Benchmarks Game parity and paired measurements."""
import hashlib
import json
import math
import os
import random
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

CASES = {
    'fasta': (1000, 700000, 'fasta.1000.out'),
    'binary-trees': (10, 16, 'binary-trees.10.out'),
    'mandelbrot': (200, 1600, 'mandelbrot.200.out'),
    'revcomp': (None, None, 'revcomp.1000.out'),
    'k-nucleotide': (None, None, 'knucleotide.1000.out'),
    'regex-redux': (None, None, 'regexredux.1000.out'),
    'nbody': (1000, 5000000, 'nbody.1000.out'),
    'spectralnorm': (100, 2000, 'spectralnorm.100.out'),
    'fannkuch': (7, 10, 'fannkuch.7.out'),
}
SBCL_CASES = tuple(CASES)
PAIRS = 5
ROOT = Path(sys.argv[2]).resolve()
SRC = ROOT/'checkout/bench/benchmarksgame'
BENDER = ROOT/'checkout/build/bender'
ENV = {k:v for k,v in os.environ.items() if not k.startswith(('BENDER_', 'DYLD_', 'SBCL_'))}
ENV.update(BENDER_NO_PROFILE='1', LC_ALL='C')
CC = os.environ.get('CC', '/usr/bin/clang')
SBCL = os.environ.get('SBCL', '/opt/homebrew/bin/sbcl')


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024), b''):
            h.update(chunk)
    return h.hexdigest()


def save(path, obj):
    path.write_text(json.dumps(obj, indent=2)+'\n')


def run(stem, argv, env=ENV, stdin=None, clock=False):
    stem.parent.mkdir(parents=True, exist_ok=True)
    argv = list(map(str, argv))
    out = stem.with_suffix('.stdout')
    err = stem.with_suffix('.stderr')
    inputs = {'stdin': str(stdin) if stdin else None, 'argv': argv,
              'policy': {k:v for k,v in env.items() if k.startswith('BENDER_') or k in ('CC','LC_ALL')}}
    try:
        with (stdin or Path('/dev/null')).open('rb') as fin, out.open('xb') as fo, err.open('xb') as fe:
            start = time.perf_counter_ns() if clock else None
            p = subprocess.run(argv, env=env, stdin=fin, stdout=fo, stderr=fe, timeout=240)
            elapsed = time.perf_counter_ns() - start if clock else None
        status = p.returncode
    except subprocess.TimeoutExpired:
        status = 'timeout'
        elapsed = None
    row = dict(inputs, status=status, elapsed_ns=elapsed, stdout_sha256=sha(out), stdout_bytes=out.stat().st_size)
    save(stem.with_suffix('.json'), row)
    return row


def image(case, mode):
    return ROOT/'images'/case/mode


def command(case, mode, n):
    if mode == 'sbcl':
        call = '(cl-user::game-main)' if n is None else f'(cl-user::game-main {n})'
        return [SBCL, '--noinform', '--no-sysinit', '--no-userinit', '--non-interactive',
                '--load', ROOT/'sbcl'/f'{case}.fasl', '--eval', call]
    if mode == 'source':
        return [BENDER, SRC/f'{case}.ben'] + ([] if n is None else [n])
    return [image(case, mode)] + ([] if n is None else [n])


def build():
    env = dict(ENV, CC=CC, BENDER_TOOLS=str(ROOT/'checkout/tools'), BENDER_NATIVE_EXECUTORS='1')
    records = {}
    for case in CASES:
        records[case] = {}
        for mode in ('off', 'default'):
            dst = image(case, mode)
            dst.parent.mkdir(parents=True, exist_ok=True)
            child_env = dict(env)
            if mode == 'off':
                child_env.update(BENDER_NATIVE_TUPLE_READ='0', BENDER_NATIVE_TUPLE_DOT='0')
            row = run(ROOT/'builds'/case/mode, [BENDER, '--aot', SRC/f'{case}.ben', '--native', '--no-auto-pgo', '-o', dst], child_env)
            c = Path(str(dst)+'-native')/'native.c'
            row['native_sha256'] = sha(c) if c.is_file() else None
            row['tuple_emitted'] = ([k for k in ('READ','DOT') if f'BENDER_NATIVE_TUPLE_{k}_HOOK' in c.read_text()]
                                    if c.is_file() else [])
            for key in ('native-executors', 'native-names'):
                m = c.parent/(key+'.txt')
                row[key] = m.read_text().splitlines() if m.exists() else []
            records[case][mode] = row
        print(case, [(m, r['status'], r['tuple_emitted']) for m,r in records[case].items()], flush=True)
        save(ROOT/'builds.json', records)


def sbcl_build():
    src = Path(__file__).resolve().parent/'sbcl'
    (ROOT/'sbcl').mkdir(exist_ok=True)
    records = {}
    for case in SBCL_CASES:
        name = src/f'{case}.lisp'
        if not name.is_file():
            continue
        dst = ROOT/'sbcl'/name.name
        dst.write_bytes(name.read_bytes())
        fasl = dst.with_suffix('.fasl')
        cmd = [SBCL, '--noinform', '--no-userinit', '--no-sysinit', '--non-interactive', '--eval',
               f'(multiple-value-bind (out warnings failure) (compile-file "{dst}" :output-file "{fasl}") (declare (ignore out warnings)) (when failure (sb-ext:exit :code 1)))']
        records[case] = run(ROOT/'sbcl-builds'/case, cmd)
    save(ROOT/'sbcl-builds.json', records)


def check():
    build_rows = json.loads((ROOT/'builds.json').read_text())
    sbcl_rows = json.loads((ROOT/'sbcl-builds.json').read_text())
    fasta = run(ROOT/'input.400000', command('fasta', 'source', 400000))
    assert fasta['status'] == 0
    perf_input = ROOT/'input.stdout'
    results = {}
    tool_sources = sorted((ROOT/'checkout/tools').glob('*.ben'))
    files = {str(p):sha(p) for p in (perf_input, Path(__file__).resolve(), BENDER, *tool_sources)}
    for record in (ROOT/'builds.json', ROOT/'sbcl-builds.json'):
        files[str(record)] = sha(record)
    for case, (small, perf, ref) in CASES.items():
        gold = sha(SRC/'expected'/ref)
        modes = ['source'] + [m for m in ('off','default') if build_rows[case][m]['status']==0]
        if sbcl_rows.get(case,{}).get('status') == 0:
            modes.append('sbcl')
        case_rows = {}
        for mode in modes:
            a = run(ROOT/'preflight'/case/f'{mode}-small', command(case, mode, small),
                    stdin=SRC/'expected/input.1000.fa' if small is None else None)
            if a['status'] == 0 and a['stdout_sha256'] == gold:
                b = run(ROOT/'preflight'/case/f'{mode}-perf', command(case, mode, perf),
                        stdin=perf_input if perf is None else None)
            else:
                b = None
            case_rows[mode] = {'small':a,'perf':b}
            files[str(SRC/f'{case}.ben')] = sha(SRC/f'{case}.ben')
            files[str(SRC/'expected'/ref)] = gold
            if mode in ('off','default'):
                files[str(image(case, mode))] = sha(image(case,mode))
            if mode == 'sbcl':
                for p in (ROOT/'sbcl'/f'{case}.lisp', ROOT/'sbcl'/f'{case}.fasl'):
                    files[str(p)] = sha(p)
                files[SBCL] = sha(Path(SBCL))
        src_perf = case_rows['source']['perf']
        oracle = src_perf['stdout_sha256'] if src_perf and src_perf['status']==0 else None
        valid = [m for m,v in case_rows.items() if v['perf'] and v['perf']['status']==0
                 and v['perf']['stdout_sha256']==oracle] if oracle else []
        results[case] = dict(oracle=oracle, valid=valid, rows=case_rows)
        print(case, 'validated:', ', '.join(valid), flush=True)
        save(ROOT/'preflight.json', results)
    save(ROOT/'manifest.json', {'files':files,'cases':results,'pairs':PAIRS,'seed':20261130})


def summarize(a, b, rng):
    logs = [math.log(y/x) for x,y in zip(a,b)]
    bootstrap = sorted(math.exp(statistics.mean(rng.choices(logs,k=PAIRS))) for _ in range(10000))
    return {'control_ns':statistics.median(a),'comparison_ns':statistics.median(b),
            'comparison_over_control':math.exp(statistics.mean(logs)),
            'interval':[bootstrap[249],bootstrap[9749]]}


def measure():
    m = json.loads((ROOT/'manifest.json').read_text())
    assert m['pairs'] == PAIRS
    assert all(sha(Path(p))==d for p,d in m['files'].items())
    (ROOT/'trials').mkdir(exist_ok=False)
    rng = random.Random(m['seed'])
    results = {}
    for case, (_,n,_) in CASES.items():
        c = m['cases'][case]
        arms = [mode for mode in ('off','default','sbcl') if mode in c['valid']]
        times = {mode:[] for mode in arms}
        failures = []
        if len(arms) >= 2 and 'default' in arms:
            for i in range(-1,PAIRS):
                order = arms if i%2==0 else arms[::-1]
                for mode in order:
                    row = run(ROOT/'trials'/case/f'{i:02d}-{mode}', command(case, mode,n),
                              stdin=ROOT/'input.stdout' if n is None else None, clock=True)
                    if row['status']!=0 or row['stdout_sha256']!=c['oracle']:
                        failures.append([i, mode, row['status']])
                    elif i>=0:
                        times[mode].append(row['elapsed_ns'])
        comparisons = {}
        if not failures:
            for a,b in (('off','default'), ('sbcl','default')):
                if len(times.get(a,[]))==len(times.get(b,[]))==PAIRS:
                    comparisons[f'{b}/{a}'] = summarize(times[a],times[b],rng)
        results[case] = dict(failures=failures,times=times,comparisons=comparisons)
        print(case, comparisons, failures,flush=True)
        save(ROOT/'results.json', results)


{'build':build, 'sbcl-build':sbcl_build, 'check':check, 'measure':measure}[sys.argv[1]]()
