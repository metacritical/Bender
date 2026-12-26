#!/usr/bin/env python3
"""AI-authored timing-free memory census for runtime variants.

For each variant (a name and a Bender checkout with build/bender and
build/libbender.a) and each workload, in VM and native-AOT mode, it records:

- peak RSS of the stock program (os.wait4 ru_maxrss; bytes on macOS, KiB on
  Linux, normalized to bytes),
- allocator requests (malloc/calloc/realloc/free) via the malloc_count
  interposer, on a copy of the program that also prints (gcstats) at exit,
- the gcstats snapshot at exit (majors, minors, fiber minors, heap bytes...),
- whether stdout matched the suite's expected output.

No wall-clock time is read or reported. Usage:

  census.py --out DIR --variant NAME=CHECKOUT[:ENV=VAL,...] ... \
      [--bench binarytrees,merkletrees,lru,json-serde] [--modes vm,aot]

The extra ENV=VAL pairs are set for every run of that variant (for example a
runtime opt-in). Results go to DIR/census.jsonl and DIR/census.md.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

EXT = Path(__file__).resolve().parent.parent
HERE = Path(__file__).resolve().parent
BENCH = {
    'binarytrees': ['16'],
    'merkletrees': ['16'],
    'lru': ['1000', '10000000'],
    'json-serde': ['sample', '10000'],
}
EXPECTED = {
    'binarytrees': 'binarytrees/expected/16_out',
    'merkletrees': 'merkletrees/expected/16_out',
    'lru': 'lru/expected/1000_10000000_out',
    'json-serde': 'json-serde/expected/sample_10000_out',
}
FOOTER = '(os/exit (do (main) 0))\n'
WRAPPER = '''(os/exit (do
  (main)
  (def census-gc (gcstats))
  (eprint "GC_CENSUS" #@(mapcat (fn [k] [" " k "=" (census-gc k)])
    [:majors :minors :fiber-minors :proc-collects :heap-bytes :heap-pages
     :slab-live-bytes :blocks :promoted-bytes :max-rss :pauses]))
  0))
'''
BASE_ENV = {
    'BENDER_NO_PROFILE': '1', 'OMP_NUM_THREADS': '1', 'VECLIB_MAXIMUM_THREADS': '1',
    'LC_ALL': 'C',
}


def output_ok(stdout, expected):
    """Exact match, or the suite's md5-of-first-two-lines form (json-serde)."""
    if stdout == expected:
        return True
    import hashlib
    lines = stdout.split(b'\n')[:2]
    return b''.join(hashlib.md5(l).hexdigest().encode() + b'\n' for l in lines) == expected


def source(bench):
    return EXT / bench / 'bender' / (bench + '.ben')


def wrapped_source(bench, out):
    text = source(bench).read_text()
    if not text.endswith(FOOTER) or text.count(FOOTER) != 1:
        raise SystemExit('unexpected footer in ' + bench)
    dst = out / 'src' / (bench + '.ben')
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_text(text[:-len(FOOTER)] + WRAPPER)
    return dst


def run_rss(argv, cwd, env):
    """Fork/exec one child, return (exit, stdout, stderr, maxrss_bytes)."""
    import tempfile
    with tempfile.TemporaryFile() as fo, tempfile.TemporaryFile() as fe:
        pid = os.fork()
        if pid == 0:
            try:
                os.chdir(cwd)
                fd = os.open(os.devnull, os.O_RDONLY)
                os.dup2(fd, 0)
                os.dup2(fo.fileno(), 1)
                os.dup2(fe.fileno(), 2)
                os.execve(argv[0], argv, env)
            finally:
                os._exit(127)
        _, status, ru = os.wait4(pid, 0)
        fo.seek(0)
        fe.seek(0)
        rss = ru.ru_maxrss if sys.platform == 'darwin' else ru.ru_maxrss * 1024
        return os.waitstatus_to_exitcode(status), fo.read(), fe.read(), rss


def build_aot(checkout, src, out):
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, BENDER_TOOLS=str(checkout / 'tools'), **BASE_ENV)
    subprocess.run([str(checkout / 'build' / 'bender'), '--aot', str(src), '--native',
                    '--no-auto-pgo', '--no-jit', '-c', '-o', str(out / 'img')],
                   cwd=checkout, env=env, stdin=subprocess.DEVNULL, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(['cc', '-std=c99', '-O2', '-fno-fast-math', '-ffp-contract=off',
                    '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_TELEMETRY=0',
                    '-I' + str(checkout / 'build'), '-I' + str(checkout / 'src/include'),
                    '-iquote', str(checkout / 'src/core'), '-I' + str(checkout / 'src/conf'),
                    str(out / 'img.c'), str(out / 'img-native' / 'native.c'),
                    str(checkout / 'build' / 'libbender.a'), '-lm', '-ldl', '-lpthread',
                    '-o', str(out / 'app')], check=True, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return out / 'app'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--variant', action='append', required=True)
    ap.add_argument('--bench', default=','.join(BENCH))
    ap.add_argument('--modes', default='vm,aot')
    ap.add_argument('--malloc-count', required=True, help='built malloc_count dylib/so')
    a = ap.parse_args()
    out = Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    preload = 'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'
    rows = []
    for spec in a.variant:
        name, rest = spec.split('=', 1)
        checkout, _, extra = rest.partition(':')
        checkout = Path(checkout)
        venv = dict(BASE_ENV, PATH=os.environ['PATH'], HOME=os.environ.get('HOME', '/tmp'))
        for kv in filter(None, extra.split(',')):
            k, v = kv.split('=', 1)
            venv[k] = v
        for bench in a.bench.split(','):
            expected = (EXT / EXPECTED[bench]).read_bytes()
            cwd = EXT / bench / 'data' if bench == 'json-serde' else out
            for mode in a.modes.split(','):
                cell = out / name / bench / mode
                cell.mkdir(parents=True, exist_ok=True)
                if mode == 'vm':
                    stock = [str(checkout / 'build' / 'bender'), str(source(bench))]
                    wrapped = [str(checkout / 'build' / 'bender'), str(wrapped_source(bench, cell))]
                else:
                    stock = [str(build_aot(checkout, source(bench), cell / 'stock'))]
                    wrapped = [str(build_aot(checkout, wrapped_source(bench, cell), cell / 'wrapped'))]
                code, so, se, rss = run_rss(stock + BENCH[bench], cwd, venv)
                mc_file = cell / 'malloc_count.txt'
                if mc_file.exists():
                    mc_file.unlink()
                wenv = dict(venv, **{preload: a.malloc_count, 'MALLOC_COUNT_OUT': str(mc_file)})
                wcode, wso, wse, wrss = run_rss(wrapped + BENCH[bench], cwd, wenv)
                mc = dict((k, int(v)) for k, v in re.findall(r'(\w+)=(\d+)', mc_file.read_text()))
                m = re.search(rb'GC_CENSUS([^\n]*)', wse)
                gc = dict((k.decode(), int(v)) for k, v in
                          re.findall(rb'([\w-]+)=(\d+)', m.group(1))) if m else None
                row = dict(variant=name, bench=bench, mode=mode, exit=code,
                           stdout_ok=output_ok(so, expected), wrapped_exit=wcode,
                           wrapped_stdout_ok=output_ok(wso, expected), max_rss=rss,
                           wrapped_max_rss=wrss, malloc=mc, gc=gc,
                           stderr=se.decode(errors='replace')[-300:])
                rows.append(row)
                print(json.dumps(row), flush=True)
                with open(out / 'census.jsonl', 'a') as f:
                    f.write(json.dumps(row) + '\n')
    lines = ['| variant | bench | mode | ok | peak RSS MiB | malloc+calloc | realloc | free | majors | minors | fiber minors | end heap MiB |',
             '|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|']
    for r in rows:
        g = r['gc'] or {}
        mc = r['malloc']
        lines.append('| %s | %s | %s | %s | %.1f | %d | %d | %d | %s | %s | %s | %.1f |' % (
            r['variant'], r['bench'], r['mode'],
            'yes' if r['stdout_ok'] and r['wrapped_stdout_ok'] and r['exit'] == 0 else 'NO',
            r['max_rss'] / 1048576, mc.get('malloc', 0) + mc.get('calloc', 0),
            mc.get('realloc', 0), mc.get('free', 0), g.get('majors'), g.get('minors'),
            g.get('fiber-minors'), (g.get('heap-bytes') or 0) / 1048576))
    (out / 'census.md').write_text('\n'.join(lines) + '\n')
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
