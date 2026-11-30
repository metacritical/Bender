#!/usr/bin/env python3
"""AI-authored mutation gate for the hoisted typed-vector bounds proof.

Run from the source worktree after `make NATIVE_EXECUTORS=1`:
  BENDER_AOT_TEST_ROOT=/private/root XDG_CACHE_HOME=/private/cache \
    python3 test/native-tvec-bounds-mutants.py
It emits the strips+hoist generated C for test/fixtures/native-tvec-bounds.ben,
(1) instruments a scratch copy with census telemetry and proves the fixture
drives hoisted accesses exactly onto the last valid index and refuses the access
one past it, at strip sizes 4096 and 1, then (2) applies each mutation to a
scratch copy of the generated C and requires the VM differential, with or without
ASan/UBSan, to catch it. The VM output is the oracle; the emitter is untouched.
The three reviewer mutants are the required ones; the two extras are reported
the same way and also must be caught.
"""
import os, pathlib, re, subprocess, sys

root = pathlib.Path(os.environ['BENDER_AOT_TEST_ROOT']) / 'bounds-mutants'
root.mkdir(parents=True, exist_ok=True)
bender = os.environ.get('BENDER_TEST_BINARY', './build/bender')
runtime_source = os.environ.get('BENDER_TEST_RUNTIME_SOURCE', 'build/c/bender.c')
fixture = 'test/fixtures/native-tvec-bounds.ben'
boundary_functions = ['up0', 'up1', 'um1', 'dn0', 'dn1', 'dm1']

def run(args, **kw):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **kw).stdout

vm = run([bender, fixture])
env = dict(os.environ, BENDER_NATIVE_EXECUTORS='1', BENDER_NATIVE_TVEC='1',
           BENDER_NATIVE_TVEC_REGION='1')
image = root / 'edge'
subprocess.run([bender, '--aot', fixture, '--native', '--no-auto-pgo', '-o', str(image)],
               env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
run([bender, 'tools/callgraph.ben', fixture, '--emit-native-lib', str(root / 'local')],
    env=dict(env, BENDER_NATIVE_TVEC_STRIPS='1', BENDER_NATIVE_TVEC_REGION_BOUNDS='1'))
original = (root / 'local/native.c').read_text()
names = {}
for line in (root / 'local/native-executors.txt').read_text().split('\n'):
    if line.strip():
        number, name = line.split()
        names[int(number)] = name
assert 'int nrh' in original, 'hoisting emitted nothing'

# Configurations: cooperative (no quantum: a 4096-iteration strip) and tiny
# quantum budgets (strips of a few rows).
configs = [('coop', 0), ('b2', 2), ('b3', 3), ('b7', 7)]
runtimes = {}
for label, budget in configs:
    obj = root / ('runtime-' + label + '.o')
    define = ['-DBENDER_QUANTUM_BUDGET=' + str(budget)] if budget else []
    run(['cc', '-O1', '-g', '-DBENDER_NATIVE_EXECUTORS', *define, '-Isrc/include',
         '-Isrc/conf', '-c', runtime_source, '-o', str(obj)])
    runtimes[label] = (obj, '1' if budget else '0')

def execute(text, label, sanitize=False):
    """Return (verdict, stderr). verdict is ok, diff, crash or timeout."""
    source = root / 'mutant.c'
    source.write_text(text)
    exe = root / 'run'
    flags = ['-O1', '-g', '-ffp-contract=off']
    if sanitize:
        flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    obj, timeslice = runtimes[label]
    run(['cc', *flags, '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS',
         '-Isrc/include', '-Isrc/conf', str(image) + '.c', str(source), str(obj),
         '-lm', '-ldl', '-lpthread', '-o', str(exe)])
    try:
        p = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           env=dict(env, BENDER_TIMESLICE=timeslice), timeout=180)
    except subprocess.TimeoutExpired:
        return 'timeout', b''
    if p.returncode != 0:
        return 'crash(%d)' % p.returncode, p.stderr
    body = b'\n'.join(x for x in p.stdout.splitlines()
                      if not x.startswith((b'image-executor ', b'native_init: '))) + b'\n'
    if not re.search(rb'native_init: available [1-9][0-9]* frame executors', p.stderr):
        return 'no-executors', p.stderr
    return ('ok' if body == vm else 'diff'), p.stderr

# ---- census: instrument a scratch copy; hoisted flags report their endpoints.
def census(label, required_sizes):
    pattern = re.compile(r'^(nrh(\d+) = .*lo \+ \((-?\d+)\) >= 0 && hi \+ \(\3\) < (rv\d+)->length;) \}$')
    fn, out = None, ['#include <stdio.h>']
    for line in original.split('\n'):
        m = re.match(r'static BenderNativeStep nx_(\d+)\(', line)
        if m:
            fn = names[int(m.group(1))]
        m = pattern.match(line)
        if m:
            line = (m.group(1) + ' fprintf(stderr, "census %s %s %d %lld %lld %lld %d\\n", "' + fn +
                    '", "' + m.group(2) + '", nrh' + m.group(2) + ', (long long)(lo + (' + m.group(3) +
                    ')), (long long)(hi + (' + m.group(3) + ')), (long long)' + m.group(4) +
                    '->length, (int)nrm); }')
        out.append(line)
    verdict, stderr = execute('\n'.join(out), label)
    assert verdict == 'ok', ('instrumented control', verdict)
    rows = [l.split() for l in stderr.decode().split('\n') if l.startswith('census ')]
    assert rows, 'no census lines'
    table = {}
    for _, name, pc, hoisted, lo, hi, length, strip in rows:
        t = table.setdefault((name, pc), dict(exact=0, wider=0, refused_at_length=0,
                                              refused_other=0, lo_exact=0, strips=set()))
        hoisted, lo, hi, length = int(hoisted), int(lo), int(hi), int(length)
        t['strips'].add(int(strip))
        if hoisted and hi == length - 1: t['exact'] += 1
        elif hoisted: t['wider'] += 1
        elif hi == length: t['refused_at_length'] += 1
        else: t['refused_other'] += 1
        if hoisted and lo == 0: t['lo_exact'] += 1
    print('census (' + label + '): fn pc | hoisted at last index | hoisted inside | refused one past | refused other | lower endpoint 0')
    for name in boundary_functions:
        pcs = sorted((k for k in table if k[0] == name), key=lambda k: int(k[1]))
        assert pcs, ('no hoisted accesses in', name)
        for key in pcs:
            t = table[key]
            print('  %-4s %-3s | %5d | %5d | %5d | %5d | %5d   strips=%s' % (
                name, key[1], t['exact'], t['wider'], t['refused_at_length'], t['refused_other'],
                t['lo_exact'], sorted(t['strips'])))
            assert t['exact'] > 0, ('never hoisted exactly onto the last index', key)
            assert t['refused_at_length'] > 0, ('never refused exactly one past', key)
        assert any(table[k]['lo_exact'] for k in pcs), ('no lower-endpoint hoist', name)
    sizes = set().union(*(t['strips'] for k, t in table.items() if k[0] in boundary_functions))
    assert required_sizes <= sizes, ('strip size not exercised', required_sizes, sizes)
    print('census (' + label + '): every boundary access hoists exactly onto the last index and is refused one past; strip caps seen:', sorted(sizes))

# ---- mutants over the unmodified generated C.
def sub(pattern, repl, text, minimum=1):
    result, count = re.subn(pattern, repl, text)
    assert count >= minimum, ('mutation did not apply', pattern)
    return result, count

def off_by_one(text):
    # hoisted exclusive upper bound `<` becomes inclusive `<=`
    return sub(r'(hi \+ \(-?\d+\) )< (rv\d+->length; \})', r'\1<= \2', text)

def skip_before_error(text):
    # affine's region bails before the loop when the source is empty, losing the
    # committed prefix the VM leaves behind before the failing access
    start = text.index('static BenderNativeStep nx_1(')
    assert names[1] == 'affine'
    end = text.index('static BenderNativeStep nx_2(')
    body = text[start:end]
    assert 'L6:;' in body
    marker = 'goto NRTV_F64_1;'
    at = body.index(marker)
    body = body[:at] + 'if (rv1->length == 0) { NX_TV_REGION_EXIT(); goto L6; }\n' + body[at:]
    return text[:start] + body + text[end:], 1

def non_affine(text):
    # unchecked non-affine (unhoisted) loads of the source receiver
    return sub(r'if \(!\(ix >= 0 && ix < 9007199254740992\.0 && ix == floor\(ix\) && ix < \(double\)rv1->length\)\) \{',
               lambda m: 'if (0 && ' + m.group(0)[4:], text, 4)

def lower_bound(text):
    # hoisted lower bound admits index -1
    return sub(r'(lo \+ \(-?\d+\) )>= 0 &&', r'\1>= -1 &&', text)

def strip_short(text):
    # hoist covers one iteration fewer than the strip executes
    return sub(r'\(int64_t\)\(nrm - 1\) \* ', '(int64_t)(nrm - 2) * ', text)

mutants = [('off-by-one (`<` -> `<=`)', off_by_one),
           ('skip-before-error', skip_before_error),
           ('non-affine unchecked load', non_affine),
           ('lower-bound (extra)', lower_bound),
           ('strip-short (extra)', strip_short)]

# A hoist covers the whole strip cap, so a cooperative 4096-row strip only hoists
# when the receiver spans all 4096 rows: n=4096 lands exactly on the last index,
# n=4097 is a full strip plus a refused (checked) tail. Small budgets hoist
# few-row strips at every position, including the last element of short arrays.
census('coop', {4096})
census('b7', set())
failures = []
print('control (unmutated generated C):')
for label, _ in configs:
    verdict, _ = execute(original, label)
    print('  %-4s %s' % (label, verdict))
    if verdict != 'ok': failures.append(('control', label, verdict))
verdict, _ = execute(original, 'coop', sanitize=True)
print('  coop+asan/ubsan', verdict)
if verdict != 'ok': failures.append(('control', 'asan', verdict))

print('mutants (a mutant is caught when output differs from the VM, or the run crashes or hangs):')
for name, mutate in mutants:
    text, count = mutate(original)
    assert text != original, name
    verdicts = {label: execute(text, label)[0] for label, _ in configs}
    verdicts['coop+asan'] = execute(text, 'coop', sanitize=True)[0]
    caught = any(v != 'ok' for v in verdicts.values())
    print('  %-28s sites=%d %s  %s' % (name, count, 'CAUGHT  ' if caught else 'SURVIVED',
                                      ' '.join('%s=%s' % kv for kv in verdicts.items())))
    if not caught: failures.append((name, verdicts))
if failures:
    sys.exit('FAILED: ' + repr(failures))
print('all mutants caught; control clean')
