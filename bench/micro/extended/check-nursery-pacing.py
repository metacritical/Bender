#!/usr/bin/env python3
"""AI-authored nursery pacing correctness gate; isolated builds, no timings."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from qualification_runtime import ROOT, check_output, replace_once, run

HERE = Path(__file__).resolve().parent
GATE = Path('src/include/bender-native-gc-gate.h')
STOCK_BASE = '#define BENDER_PLAIN_FIBER_MINOR_BASE ((size_t) 8 << 20)'
STOCK_SCALE = '#define BENDER_PLAIN_FIBER_MINOR_SCALE 96'
VARIANTS = (('stock',8192,96), ('old-trigger-control',0,256), ('lower-base-candidate',0,96))
WORK = ('binarytrees','merkletrees','lru','json-serde')


def copy_sources(dst):
    for name in ('src','tools','bootstrap','aot-build'):
        shutil.copytree(ROOT/name,dst/name,ignore=shutil.ignore_patterns('__pycache__'))
    shutil.copyfile(ROOT/'Makefile',dst/'Makefile')
    (dst/'test/c').mkdir(parents=True)
    for file in ('test/native-pc0-entry.mk','test/c/test-vm-gc-gate-live.c'):
        shutil.copyfile(ROOT/file,dst/file)


def isolated_env(work):
    env = {k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','GC_GATE_'))
           and k not in ('MAKEFLAGS','MFLAGS','MAKELEVEL','MAKEOVERRIDES','GNUMAKEFLAGS')}
    env.update(LC_ALL='C',BENDER_JIT='off',BENDER_NO_PROFILE='1',BENDER_LANES='0',
               BENDER_GC_SCOPED_FULLROOTS='1',BENDER_GC_SCOPED_MODE='full',BENDER_ANE='0',
               BENDER_TOOLS=str(work/'tools'))
    for key in ('HOME','TMPDIR','XDG_CACHE_HOME','BENDER_AOT_TEST_ROOT'):
        folder = work/key.lower()
        folder.mkdir()
        env[key] = str(folder)
    return env


def build(work, env, base, scale):
    result = run(['make','-j2','NATIVE_EXECUTORS=1','BENDER_ANE=0',
                  f'GC_GATE_EXPECT_FLAGS=-DGC_GATE_EXPECT_PLAIN_BASE_KIB={base} -DGC_GATE_EXPECT_PLAIN_SCALE={scale}',
                  'build/bender','build/bender.h','build/libbender-vm.a','test-vm-gc-gate-live'],
                 work,env,timeout=900)
    if result.returncode:
        raise ValueError(f'{work.name}: isolated runtime build or GC gate failed:\n{(result.stdout+result.stderr)[-5000:].decode(errors="replace")}')
    witness = b'Live GC gate: 12 exact VM C-return and native helper dispatch checks'
    if result.stdout.splitlines().count(witness) != 2:
        raise ValueError(f'{work.name}: missing live route checks')


def image(work, env, source, output, native):
    flags = ['--native','--no-auto-pgo'] if native else []
    z = run([work/'build/bender','--no-jit','--aot',source,*flags,'-o',output],work,env,timeout=240)
    if z.returncode or not output.is_file():
        raise ValueError(f'{work.name}: AOT package failed: {(z.stdout+z.stderr)[-2400:]!r}')


def outputs(work, env, specs, canonical):
    builds = work/'images'
    builds.mkdir()
    for row in WORK:
        conf = specs[row]
        if conf['cmp'] != ('exact-or-md5-lines' if row == 'json-serde' else 'exact'):
            raise ValueError(f'{row}: workload output contract changed')
        args, expected = conf['check'], (HERE/conf['expected']['check']).read_bytes()
        source = HERE/row/'bender'/f'{row}.ben'
        folder = HERE/row/conf['cwd'] if row == 'json-serde' else work
        plain, native = builds/(row+'-plain'), builds/(row+'-native')
        image(work,env,source,plain,False)
        image(work,env,source,native,True)
        for mode, argv in (('VM',[work/'build/bender','--no-jit',source]),('plain',[plain]),('native',[native])):
            z = run([*argv,*args],folder,env,timeout=120)
            raw = z.stdout
            if row == 'json-serde':
                lines = raw.split(b'\n')
                if len(lines) != 3 or lines[-1]:
                    raise ValueError(f'{work.name}/{mode}: JSON output requires two complete lines')
                z.stdout = b''.join(hashlib.md5(line).hexdigest().encode('ascii')+b'\n' for line in lines[:2])
            check_output(z,expected,f'{work.name}/{mode}/{row}')
            if canonical.setdefault(row,raw) != raw:
                raise ValueError(f'{work.name}/{mode}/{row}: raw output differs across arms')


def check(work):
    text = (ROOT/GATE).read_text(encoding='utf-8')
    specs = json.loads((HERE/'manifest.json').read_text())['benchmarks']
    canonical = {}
    for label, base, scale in VARIANTS:
        dst = work/label
        dst.mkdir()
        copy_sources(dst)
        # Update exactly two load-bearing definitions in the local copy only.
        updated = replace_once(text,STOCK_BASE,STOCK_BASE if base else '#define BENDER_PLAIN_FIBER_MINOR_BASE ((size_t) 0)')
        updated = replace_once(updated,STOCK_SCALE,f'#define BENDER_PLAIN_FIBER_MINOR_SCALE {scale}')
        (dst/GATE).write_text(updated,encoding='utf-8')
        env = isolated_env(dst)
        build(dst,env,base,scale)
        env.update(BENDER_HEAP_VERIFY='1',BENDER_GC_VERIFY='1')
        outputs(dst,env,specs,canonical)
        print(f'Nursery pacing {label}: 24 live dispatch checks and 12 exact workload outputs',flush=True)
    if (ROOT/GATE).read_text(encoding='utf-8') != text:
        raise ValueError('checkout GC gate changed during qualification')


def main():
    try:
        with tempfile.TemporaryDirectory(prefix='bender-nursery-pacing-') as folder:
            check(Path(folder).resolve())
    except (OSError,ValueError,subprocess.TimeoutExpired) as exc:
        sys.exit(f'Nursery pacing correctness failed: {exc}')


if __name__ == '__main__':
    main()
