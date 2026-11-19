#!/usr/bin/env python3
"""AI-authored diagnostic-only Mandelbrot AOT build/parity pipeline; no timings.
Uses archived generated C and runtime. Creates a new mkdtemp per invocation.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
FACTORS = {
    'Tn': 'Disable telemetry in generated native.c/image only; archived runtime counters remain.',
    'G': 'PC0 bounded-number parameter gate; elide proven numeric producer guards, retain captured-limit guard.',
    'C': 'Cache actual validated captured limit once per executor invocation, never hard-code 50.',
    'P': 'Remove native backedge poll: interrupt/quantum semantics relaxed.',
    'F': 'Use local boxed 11-slot frame; spill all slots at every exit; poll/resume retained.',
    'D': 'PC0 fast clone enters L0 directly; arbitrary-PC resumes use original switch.',
    'Q': 'Reverse intervention: return to VM at PC3 after every native backedge poll.',
}
SPECS = [
    ('B', []), ('Tn', ['Tn']), ('W', []),
    ('W_G', ['G']), ('W_C', ['C']), ('W_P', ['P']),
    ('W_F', ['F']), ('W_D', ['D']), ('W_Q', ['Q']),
    ('W_Tn', ['Tn']), ('W_GC', ['G','C']),
    ('W_GCF', ['G','C','F']), ('W_GCFD', ['G','C','F','D']),
    ('W_GCFDP', ['G','C','F','D','P']),
    ('W_GCFDPTn', ['G','C','F','D','P','Tn']),
]

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'expected one match, got {text.count(old)}: {old[:100]}')
    return text.replace(old, new, 1)


def executor(source):
    start = source.index('static BenderNativeStep nx_1(')
    end = source.index('\n#if defined(__GNUC__) && !defined(__clang__)\n#pragma GCC pop_options', start)
    return start, end, source[start:end]


def transform(source, name, factors):
    if name in ('B', 'Tn'):
        return source
    start, end, original = executor(source)
    fast = original.replace('static BenderNativeStep nx_1(', 'static BenderNativeStep nx_1_fast(', 1)
    if 'Q' in factors:
        # Apply to both fast and resume clones: Q is an injected recurring boundary.
        edge = 'goto L3;\nL22:;'
        original = replace_once(original, edge, 'NX_EXIT(3,BENDER_NATIVE_VM);\nL22:;')
        fast = replace_once(fast, edge, 'NX_EXIT(3,BENDER_NATIVE_VM);\nL22:;')
    if 'G' in factors:
        # cr/ci checked in wrapper; zi/zr/i start numeric; bounded cr/ci and
        # escape test ensure finite arithmetic, so computed producers are numbers.
        fast = re.sub(r'^NX_NUM\((\d+),(\d+)\);$',
                      lambda m: m[0] if m[1] == '5' and m[2] == '4' else '',
                      fast, flags=re.M)
    if 'C' in factors:
        fast = replace_once(fast, 'Bender *s = f->data + f->frame;',
                            'Bender *s = f->data + f->frame;\nint nx_limit_loaded = 0; Bender nx_limit;')
        fast = replace_once(fast, 'L3:;\n{ BenderFunction', 'L3:;\nif (!nx_limit_loaded) {\n{ BenderFunction')
        fast = replace_once(fast, 'NX_TICK(); NX_RETIRE(3); }',
                            'nx_limit = s[5]; nx_limit_loaded = 1; }\n}\ns[5] = nx_limit; NX_TICK(); NX_RETIRE(3);')
    if 'P' in factors:
        fast = replace_once(fast, 'NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,BENDER_NATIVE_INTERRUPT);', 'NX_EDGE(); /* diagnostic P: poll omitted */')
    if 'F' in factors:
        fast = replace_once(fast, 'Bender *s = f->data + f->frame;',
                            'Bender *frame_s = f->data + f->frame;\nBender slots[11]; memcpy(slots, frame_s, sizeof slots); Bender *s = slots;')
        fast = replace_once(fast, '(s - BENDER_FRAME_SIZE)', '(frame_s - BENDER_FRAME_SIZE)')
        fast = replace_once(fast, '#define NX_EXIT(K,R) do { *pc',
                            '#define NX_EXIT(K,R) do { memcpy(frame_s, slots, sizeof slots); *pc')
        # Unreachable for PC0 fast entries, but keep default-exit spill explicit.
        fast = replace_once(fast, 'default: return BENDER_NATIVE_VM; }',
                            'default: memcpy(frame_s, slots, sizeof slots); return BENDER_NATIVE_VM; }')
    if 'D' in factors:
        fast = re.sub(r'switch \(\*pc - d->bytecode\) \{.*?default: .*?; \}', 'goto L0;', fast, count=1, flags=re.S)
    # Keep clone boundaries explicit and identical across W controls; W pays
    # this boundary too, preventing accidental inline/layout confounding.
    fast = fast.replace('static BenderNativeStep nx_1_fast(', 'static __attribute__((noinline)) BenderNativeStep nx_1_fast(', 1)
    original = original.replace('static BenderNativeStep nx_1(', 'static __attribute__((noinline)) BenderNativeStep nx_1_resume(', 1)
    gate = ''
    if 'G' in factors:
        gate = '''Bender *s = f->data + f->frame;
if (!bender_checktype(s[0],BENDER_NUMBER) || !bender_checktype(s[1],BENDER_NUMBER) ||
    !(s[0].number >= -2.0 && s[0].number <= 2.0 && s[1].number >= -2.0 && s[1].number <= 2.0))
    return nx_1_resume(f,d,pc);
'''
    wrapper = '''static BenderNativeStep nx_1(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
if (*pc != d->bytecode) return nx_1_resume(f,d,pc);
''' + gate + 'return nx_1_fast(f,d,pc);\n}\n'
    return source[:start] + original + '\n' + fast + '\n' + wrapper + source[end:]


def run(cmd, log):
    result = subprocess.run(list(map(str, cmd)), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log.write_bytes(result.stdout)
    if result.returncode:
        raise RuntimeError(f'command failed ({result.returncode}); see {log}')
    return result.stdout.decode(errors='replace')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--archive', type=Path, default=Path('/tmp/bender-clbg-hyr8MRI1'))
    p.add_argument('--manifest', type=Path, default=HERE/'variants/manifest.json')
    p.add_argument('--cc', default='/usr/bin/clang')
    args = p.parse_args()
    archive = args.archive.resolve()
    checkout = archive/'checkout'
    image = archive/'images/mandelbrot/default.c'
    native = archive/'images/mandelbrot/default-native/native.c'
    exact = archive/'images/mandelbrot/default'
    lib = checkout/'build/libbender.a'
    # Pin original evidence; refuse silent archive drift.
    assert sha(exact) == 'b8b1f7f67d836b4a7c320275c95f63b87a2b184c3ea75daa5513b99e75298343'
    assert sha(lib) == '190c063766550e74a65a015767b597763ac560d9de664bc3a00f7102ee04796b'
    scratch = Path(tempfile.mkdtemp(prefix='mandel-cost-'))
    print(scratch, flush=True)
    shutil.copy2(image, scratch/'image.c')
    source = native.read_text()
    metadata = {'schema':1, 'authorship':'AI-authored under user direction',
                'created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
                'scratch':str(scratch), 'host':platform.platform(),
                'compiler':subprocess.check_output([args.cc,'--version'],text=True),
                'factors':FACTORS, 'frozen':False, 'variants':[],
                'input_hashes':{str(x):sha(x) for x in (image,native,lib,exact,checkout/'build/bender.h',checkout/'src/include/bender.h')},
                'oracle':{'argv':[str(exact),'<N>'], 'env':{'BENDER_NO_PROFILE':'1','LC_ALL':'C'},
                          'sizes':[8,16,24,32,64,200,512,1600]},
                'script_sha256':sha(__file__)}
    env = dict(os.environ, BENDER_NO_PROFILE='1', LC_ALL='C')
    oracles = {}
    for n in metadata['oracle']['sizes']:
        proc = subprocess.run([str(exact),str(n)],env=env,capture_output=True,check=True)
        oracles[n] = proc.stdout
        (scratch/f'oracle-{n}.pbm').write_bytes(proc.stdout)
        if n == 200:
            assert proc.stdout == (ROOT/'bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()
    for name, factors in SPECS:
        directory = scratch/name
        directory.mkdir()
        code = directory/'native.c'
        code.write_text(transform(source,name,factors))
        binary = directory/'mandelbrot'
        cmd = [args.cc,'-O3','-fwrapv','-fno-math-errno','-fno-trapping-math','-ffp-contract=off','-w',
               '-DBENDER_AOT_NATIVE_INIT']
        if 'Tn' in factors:
            cmd += ['-DBENDER_NATIVE_TELEMETRY=0']
        cmd += ['-I',str(checkout/'build'),'-I',str(checkout/'src/include'),str(scratch/'image.c'),str(code),str(lib),'-lm','-lpthread','-o',str(binary)]
        run(cmd, directory/'build.log')
        assembly = run(['/usr/bin/otool','-tvV',binary],directory/'linked.asm')
        run(['/usr/bin/nm','-an',binary],directory/'symbols.txt')
        (directory/'source.diff').write_text(subprocess.run(['/usr/bin/diff','-u',str(native),str(code)],capture_output=True,text=True).stdout)
        checks = []
        for n, expected in oracles.items():
            proc = subprocess.run([str(binary),str(n)],env=env,capture_output=True)
            (directory/f'parity-{n}.stderr').write_bytes(proc.stderr)
            assert proc.returncode == 0 and proc.stdout == expected, (name,n,proc.returncode)
            checks.append({'n':n,'bytes':len(proc.stdout),'sha256':hashlib.sha256(proc.stdout).hexdigest(),'status':0})
        entry = {'name':name,'factors':factors,'binary':str(binary),'binary_sha256':sha(binary),
                 'native_c':str(code),'native_sha256':sha(code),'argv':cmd,
                 'parity':checks,'assembly':str(directory/'linked.asm'),
                 'source_diff':str(directory/'source.diff'),
                 'classification':('semantics-relaxing' if 'P' in factors else 'benchmark-conditioned' if 'C' in factors else 'preserving diagnostic'),
                 'linked_symbols':{symbol:('_'+symbol+':') in assembly for symbol in ['nx_1','nx_1_fast','nx_1_resume']}}
        metadata['variants'].append(entry)
        print(name, 'parity OK', sha(binary), flush=True)
    metadata['exact_baseline'] = {'binary':str(exact),'sha256':sha(exact)}
    metadata['frozen'] = True
    args.manifest.parent.mkdir(parents=True,exist_ok=True)
    args.manifest.write_text(json.dumps(metadata,indent=2)+'\n')
    (scratch/'manifest.json').write_text(json.dumps(metadata,indent=2)+'\n')
    print('FROZEN',args.manifest,flush=True)


if __name__ == '__main__':
    main()
