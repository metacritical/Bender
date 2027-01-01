"""Compare the captured and single-buffer FASTA implementations on Apple Silicon.

The compiler probe and debugger are separate from all timed processes.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter_ns
from unittest.mock import patch

import applications as app
from application_shapes import disassemble, text_symbols


SIZE = 700000
SOURCES = {'original': app.GAME / 'fasta.ben',
           'buffered': app.GAME / 'variants/fasta-buffered.ben'}
ORACLE = app.module('fasta_reference', app.GAME / 'game_fasta_reference.py')


def command(argv, n):
    return [*argv, '--eval', f'(game-main {n})'] if argv[0] == 'sbcl' else [*argv, str(n)]


def check_outputs(out, commands, report):
    report['checks'] = {}
    for n in ORACLE.CHECK_SIZES:
        expected = ORACLE.render(n)
        if n in (400000, SIZE):
            ORACLE.checked_digest(n, expected)
        if n == 1000 and expected != (app.GAME / 'expected/fasta.1000.out').read_bytes():
            raise ValueError('small reference differs')
        row = report['checks'][str(n)] = {}
        for label, argv in commands.items():
            p = subprocess.run(command(argv, n), env=app.ENV, cwd=out, stdin=subprocess.DEVNULL,
                               capture_output=True, check=True, timeout=90)
            if p.stdout != expected or p.stderr:
                raise ValueError((label, n, p.stderr[:500]))
            row[label] = sha256(p.stdout).hexdigest()
        app.write_json(out / 'results.json', report)


def generator_hits(folder, mode, buffered):
    """Check the arithmetic of all eight draws at N=1 in the actual timed executable."""
    names = (folder / f'{mode}-native/native-executors.txt').read_text().splitlines()
    wanted = 'write-random' if buffered else 'gen-random'
    ident, = [s.split()[0] for s in names if s.split()[1] == wanted]
    symbol = f'nx_{ident}'
    listing = (folder / f'{mode}-linked.log').read_text()
    match = re.search(rf'^([0-9a-f]+) <_{symbol}>:\n(.*?)(?:\n\n|\Z)', listing, re.M | re.S)
    if not match:
        raise ValueError(f'no executor for {wanted}')
    base, body = match.groups()
    probes = []
    for op in ('fmul', 'fdiv', 'sdiv') if buffered else ('fmul', 'fdiv'):
        address, = re.findall(rf'^([0-9a-f]+):\s+{op}\s', body, re.M)
        probes.append((symbol, int(address, 16) - int(base, 16), op))
    if buffered:
        generic, = re.findall(rf'^[0-9a-f]+ <_(nxls_{symbol}_\d+_g)>:', listing, re.M)
        probes.append((generic, 0, 'entry'))
    cmd = ['lldb', '--batch', '--no-lldbinit',
           '-o', 'settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS',
           '-o', 'process handle SIGBUS SIGSEGV -p true -s false -n false']
    for name, offset, _ in probes:
        cmd.extend(['-o', f'breakpoint set -n {name} -G true -K false -R {offset:#x}'])
    cmd.extend(['-o', 'process launch -i /dev/null -o /dev/null -- 1',
                '-o', 'breakpoint list', folder / mode])
    log = app.capture(folder, mode + '-hits', cmd)
    hits = re.findall(r"^\d+: name = '(\w+)', locations = 1, resolved = 1, hit count = (\d+)", log, re.M)
    if 'exited with status = 0 ' not in log or hits != [(name, '8') for name, _, _ in probes]:
        raise ValueError((wanted, mode, hits))
    return [dict(symbol=name, offset=offset, op=op, hits=int(hit[1]))
            for (name, offset, op), hit in zip(probes, hits)]


def control(folder, original, build):
    """Replay the exact Clang command on a private copy, starting the search in its generic path."""
    argv = (folder / 'c.args').read_bytes().decode().split('\0')[:-1]
    source = folder / 'c-native/native.c'
    if argv.count(str(source)) != 1 or argv[-2:] != ['-o', str(folder / 'c')]:
        raise ValueError('unexpected Clang command for the generic-loop control')
    generic, = [s for s in build['linked_symbols'] if re.fullmatch(r'nxls_nx_\d+_\d+_g', s)
                and s.startswith(f'nxls_{original}_')]
    flag = generic[:-1] + 'spec_'
    declaration = f'static int {flag} = 1;'
    code = source.read_text()
    if code.count(declaration) != 1 or f'return {generic}(' not in code:
        raise ValueError('no single speculative search flag')
    copy = folder / 'generic.c'
    copy.write_text(code.replace(declaration, f'static int {flag} = 0;'))
    exe = folder / 'generic'
    argv[argv.index(str(source))] = str(copy)
    argv[-1] = str(exe)
    app.run(folder, 'generic-build', ['/usr/bin/clang', *argv])
    disassemble(app.capture, folder, exe, 'generic-linked', [original])
    return dict(flag=flag, source_sha256=app.sha(copy), executable_sha256=app.sha(exe))


def profile(folder, source, n):
    dst = folder / 'telemetry'
    dst.mkdir()
    compiler = dst / 'clang-probe'
    compiler.write_text('#!/bin/sh\nexec /usr/bin/clang -DBENDER_NATIVE_LOOP_STRIP_PROBE=1 "$@"\n')
    compiler.chmod(0o700)
    with patch.dict(app.ENV, CC=str(compiler), BENDER_WPO_SITES='1'):
        app.aot(dst, source, 'c')
        app.run(dst, 'profile', [dst / 'c', '--work-profile', 'work.json', n])
    expected = ORACLE.checked_digest(n, ORACLE.render(n))
    if app.sha(dst / 'profile.stdout') != expected:
        raise ValueError('profile output differs')
    sites = json.loads((dst / 'work.json.sites.json').read_text())
    if sites['dropped'] or sites['truncated']:
        raise ValueError('incomplete site profile')
    return dict(work=json.loads((dst / 'work.json').read_text()),
                probes=[l for l in (dst / 'profile.stderr').read_text().splitlines()
                        if l.startswith('loop-strip')])


def build(out, report):
    c = app.GAME / 'ports/c/fasta.c'
    exe = out / 'clang'
    app.run(out, 'clang-build', ['/usr/bin/clang', c, '-std=c11', '-O3', '-ffp-contract=off',
                                 '-fno-fast-math', '-lm', '-o', exe])
    syms = text_symbols(app.capture, out, exe, 'clang')
    disassemble(app.capture, out, exe, 'clang', [s for s in ('main', 'randomseq') if s in syms])
    report['clang'] = dict(source_sha256=app.sha(c), listing_sha256=app.sha(out / 'clang.log'))
    commands = {'clang': [exe]}
    for label in ('sbcl', 'sbcl-best'):
        report[label] = app.lisp(out, label, app.GAME / label / 'fasta.lisp', [])
        commands[label] = [*app.SBCL, '--load', out / (label + '.fasl')]
    for name, source in SOURCES.items():
        dst = out / name
        dst.mkdir()
        info = report[name] = dict(source_sha256=app.sha(source), definitions=app.bytecode(dst, source))
        commands[name + '-vm'] = [app.BENDER, '--no-jit', source]
        # Record the native compile/link invocation without changing any flags.
        compiler = dst / 'clang-record'
        compiler.write_text('''#!/bin/sh
for arg do
  case "$arg" in */native.c) printf '%s\\0' "$@" > "${0%/*}/cc.args"; break;; esac
done
exec /usr/bin/clang "$@"
''')
        compiler.chmod(0o700)
        for mode in ('c', 'direct'):
            with patch.dict(app.ENV, CC=str(compiler), BENDER_WPO_NOTES='1', BENDER_NATIVE_LOOP_STRIP_LOG='1'):
                image = info[mode] = app.aot(dst, source, mode)
            (dst / 'cc.args').rename(dst / f'{mode}.args')
            image['probes'] = generator_hits(dst, mode, name == 'buffered')
            commands[f'{name}-{mode}'] = [dst / mode]
            if mode == 'c' and name == 'buffered':
                info['control'] = control(dst, image['probes'][0]['symbol'], image)
                commands['buffered-generic-control'] = [dst / 'generic']
        info['profile'] = profile(dst, source, SIZE)
    return commands


def measure(out, commands, report):
    labels = list(commands)
    if len(labels) != 10:
        raise ValueError('the balanced design requires ten arms')
    # Each ordered pair of distinct arms occurs once as consecutive processes.
    orders = [[labels[(i + j) % 10] for j in (0, 1, 9, 2, 8, 3, 7, 4, 6, 5)] for i in range(10)]
    expected = ORACLE.checked_digest(SIZE, ORACLE.render(SIZE))
    output = out / 'stdout'
    report['commands'] = {k: list(map(str, command(v, SIZE))) for k, v in commands.items()}
    report['blocks'] = []
    for i, order in enumerate([labels, *orders]):
        row = dict(order=order, ms={}, sha256={})
        for label in order:
            with output.open('wb') as stream:
                start = perf_counter_ns()
                p = subprocess.run(report['commands'][label], env=app.ENV, cwd=out, stdin=subprocess.DEVNULL,
                                   stdout=stream, stderr=subprocess.PIPE, check=True, timeout=90)
                row['ms'][label] = (perf_counter_ns() - start) / 1e6
            row['sha256'][label] = app.sha(output)
            if p.stderr or row['sha256'][label] != expected:
                raise ValueError((label, i, p.stderr[:500]))
        if i:
            report['blocks'].append(row)
        else:
            report['warmup'] = row
        app.write_json(out / 'results.json', report)
    report['medians'] = {k: median(row['ms'][k] for row in report['blocks']) for k in labels}
    app.write_json(out / 'results.json', report)
    print(report['medians'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    out = parser.parse_args().out.resolve()
    if app.ROOT == out or app.ROOT in out.parents:
        parser.error('use a fresh directory outside the checkout')
    out.mkdir(parents=True)
    # This historical source comparison requires the separate floating
    # generator for its eight-hit witness. AI-authored by OpenAI GPT-6.3 Astra.
    app.ENV.update(BENDER_JIT='off', BENDER_NUM_THREADS='1', XDG_CACHE_HOME=str(out / 'cache'),
                   BENDER_WPO_STATE_U32='0')
    head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=app.ROOT, text=True).strip()
    version = app.capture(out, 'version', [app.BENDER, '-v']).strip()
    if head[:9] not in version:
        raise ValueError('rebuild the current Bender revision')
    report = dict(revision=head, version=version, size=SIZE, runner_sha256=app.sha(Path(__file__)),
                  clang_version=app.capture(out, 'clang-version', ['/usr/bin/clang', '--version']).strip(),
                  sbcl_version=app.capture(out, 'sbcl-version', ['sbcl', '--version']).strip(),
                  scope='whole-process ms; production WPO with STATE_U32=0; no JIT or PGO; generic control edits generated C')
    commands = build(out, report)
    check_outputs(out, commands, report)
    measure(out, commands, report)


if __name__ == '__main__':
    main()
