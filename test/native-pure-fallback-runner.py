#!/usr/bin/env python3
"""AI-authored serial POSIX registration for existing pure-fallback fixtures.

One current Make generation, two matched-ABI runtimes, one isolated seam runtime.
No fixture assertion changes, copied generated inputs, or historical crash runs.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
OWNED_CASES = (
    ('full-lazy', {}),
    ('narrow-lazy', {'BENDER_GC_SCOPED_FULLROOTS': '0'}),
    ('full-preexisting', {'PREEXISTING': '1'}),
    ('narrow-preexisting', {'BENDER_GC_SCOPED_FULLROOTS': '0', 'PREEXISTING': '1'}),
    ('narrow-preexisting-aged', {'BENDER_GC_SCOPED_FULLROOTS': '0', 'PREEXISTING': '1', 'AGED': '1'}),
    ('full-top', {'TOPLEVEL': '1'}),
    ('narrow-top', {'BENDER_GC_SCOPED_FULLROOTS': '0', 'TOPLEVEL': '1'}),
)
FIXTURES = {'originals': 'native-leaf-originals.c', 'owned': 'native-leaf-owned.c',
            'wrapper': 'native-pure-leaf-wrapper.c', 'profile': 'native-pure-leaf-profile.c'}



def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def source_sections():
    # These are the exact amalgamation inputs named by the current producer.
    boot = (ROOT / 'src/boot/boot.ben').read_text().split('  # Create amalgamation', 1)[1]
    return re.findall(r'"(src/core/[^"\n]+\.[ch])"', boot)


def input_hashes(config):
    paths = {ROOT / name for name in source_sections()}
    paths.update((ROOT / 'src/core').glob('*.h'))
    paths.update((ROOT / 'src/boot').glob('*'))
    paths.update((ROOT / 'src/include').glob('*.h'))
    paths.update((ROOT / 'src/conf').glob('*.h'))
    paths.update(ROOT / name for name in (
        'Makefile', 'src/mainclient/shell.c', 'tools/patch-header.ben',
        'tools/callgraph.ben', 'tools/mkimage.ben', 'tools/native-pure-leaf.ben',
        'tools/loop-executor.ben', 'tools/loop-executor-call.ben',
        'tools/native-inline.ben', 'tools/native-inline-tree.ben', 'tools/native-spec.ben', 'tools/native-spec-cfun.ben', 'tools/infer.ben',
        'test/native-pure-fallback-runner.py', 'test/native-pure-fallback-runner-test.py',
        'test/native-pure-fallback-abi.h',
        'test/tier-a-pure-fallback.py', 'test/native-pure-leaf-membership.py',
        'test/native-pure-leaf-rejections.py', 'test/native-leaf-observe-restore.c'))
    paths.update(ROOT / 'test' / name for name in FIXTURES.values())
    # tools/callgraph.ben is only the entry point; its phases are modules.
    paths.update((ROOT / 'tools').glob('callgraph-*.ben'))
    paths.add(config)
    if (ROOT / 'config.mk').exists():
        paths.add(ROOT / 'config.mk')
    return {str(path.resolve()): digest(path) for path in sorted(paths) if path.is_file()}


def verify_source(source, config):
    text = source.read_text()
    if not text.startswith('/* Amalgamated'):
        raise ValueError('full configured amalgamation required, not BENDER_NO_AMALG')
    # Same source-correspondence contract as callback-refresh-build-check.py,
    # extended to every core/header section emitted by boot.ben.
    # The producer expands selected core fragments before emitting sections.
    boot = (ROOT / 'src/boot/boot.ben').read_text()
    inline_files = re.search(r'\(each header \[([^\]]+)\]', boot).group(1)
    # boot.ben interleaves src/include headers with src/core sections and
    # delimits both with a path comment followed by a matching #line.
    section_end = re.compile(
        r'\n/\* (?P<path>src/(?:core|include)/[^"\n]+) \*/\n#line 0 "(?P=path)"\n|'
        r'\n#include "bender.h"|\n/\* Windows work around|'
        r'\n#if defined\(BENDER_EV\) && defined\(BENDER_ROOT_TURN_REUSE\)\n\n/\* src/core/ev_root_driver|'
        r'\nstatic const unsigned char bender_core_image_bytes'
    )
    for name in source_sections():
        marker = '#line 0 "' + name + '"\n'
        expected = (ROOT / name).read_text().replace('#include "ev_root_driver.inc"', '')
        for header in re.findall(r'"([^"]+)"', inline_files):
            directive = '#include "' + header + '"'
            if directive in expected:
                expected = expected.replace(directive, (ROOT / 'src/core' / header).read_text())
        expected = expected.replace('\r', '').strip()
        if text.count(marker) != 1:
            raise ValueError('missing or duplicate amalgamation section: ' + name)
        segment = section_end.split(text.split(marker, 1)[1], maxsplit=1)[0].strip()
        if segment != expected:
            raise ValueError('stale or mismatched amalgamation section: ' + name)
    configured = (ROOT / 'src/include/bender.h').read_text().replace(
        '#include "benderconf.h"', config.read_text())
    if (ROOT / 'build/bender.h').read_text() != configured:
        raise ValueError('generated configured public header mismatch')


def seal(out, paths):
    manifest = json.loads((out / 'provenance.json').read_text())
    for path in paths:
        name = str(Path(path).resolve())
        value = digest(path)
        if name in manifest['artifacts'] and manifest['artifacts'][name] != value:
            raise ValueError('frozen artifact changed: ' + name)
        manifest['artifacts'][name] = value
    (out / 'provenance.json').write_text(json.dumps(manifest, indent=2) + '\n')


def verify_hashes(hashes):
    for name, expected in hashes.items():
        if digest(name) != expected:
            raise ValueError('frozen input/artifact changed: ' + name)


def clean_environment(out):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('BENDER_', 'JANET_')) and k not in
           ('PREEXISTING', 'AGED', 'TOPLEVEL', 'STRICT_PROFILE', 'COLD_STRICT_PROFILE',
            'PYTHONOPTIMIZE', 'MAKEFLAGS', 'MFLAGS', 'MAKEFILES', 'GNUMAKEFLAGS',
            'CC', 'HOSTCC', 'CFLAGS',
            'CPPFLAGS', 'CXXFLAGS', 'LDFLAGS', 'CPATH', 'C_INCLUDE_PATH',
            'CPLUS_INCLUDE_PATH', 'LIBRARY_PATH', 'SDKROOT', 'MACOSX_DEPLOYMENT_TARGET',
            'NATIVE_EXECUTORS', 'NATIVE_COMMIT_PROBE', 'NODOCSTRINGS', 'NOSOURCEMAPS')}
    for key, folder in (('XDG_CACHE_HOME', 'cache'), ('BENDER_AOT_TEST_ROOT', 'aot'),
                        ('TMPDIR', 'tmp')):
        path = out / folder
        path.mkdir()
        env[key] = str(path)
    # No BENDER_NO_PROFILE: bootstrap and actual-emitter production need PGO.
    env['BENDER_LANES'] = '0'
    return env


def native_mode_flags(flags, enabled):
    # bender.h enables the tier by default on supported hosts. Clear both
    # caller definitions before selecting the requested ABI explicitly.
    selected = '-DBENDER_NATIVE_EXECUTORS' if enabled else '-DBENDER_NO_NATIVE_EXECUTORS'
    return flags + ['-UBENDER_NATIVE_EXECUTORS', '-UBENDER_NO_NATIVE_EXECUTORS', selected]


def run(out, label, argv, env):
    if (out / 'provenance.json').exists():
        frozen = json.loads((out / 'provenance.json').read_text())
        verify_hashes(frozen['inputs'])
        verify_hashes(frozen['artifacts'])
    argv = list(map(str, argv))
    journal = out / 'commands.json'
    records = json.loads(journal.read_text()) if journal.exists() else []
    record = {'label': label, 'argv': argv, 'cwd': str(ROOT),
              'environment': {k: v for k, v in env.items() if k.startswith(
                  ('BENDER_', 'XDG_', 'ASAN_', 'UBSAN_')) or k in
                  ('TMPDIR', 'PREEXISTING', 'AGED', 'TOPLEVEL', 'STRICT_PROFILE', 'COLD_STRICT_PROFILE')}}
    records.append(record)
    journal.write_text(json.dumps(records, indent=2) + '\n')
    with (out / (label + '.out')).open('wb') as stdout, (out / (label + '.err')).open('wb') as stderr:
        completed = subprocess.run(argv, cwd=ROOT, env=env, stdout=stdout, stderr=stderr)
    record['exit'] = completed.returncode
    journal.write_text(json.dumps(records, indent=2) + '\n')
    print(label, completed.returncode, flush=True)
    if completed.returncode:
        # In particular 77 is topology NOT established, never a successful skip.
        raise subprocess.CalledProcessError(completed.returncode, argv)
    return (out / (label + '.out')).read_text()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default=os.environ.get('CC', 'cc'))
    parser.add_argument('--cflags', default='-O1 -g -ffp-contract=off')
    parser.add_argument('--ldflags', default='')
    parser.add_argument('--libs', default='-lm -lpthread -ldl')
    parser.add_argument('--config', type=Path, default=ROOT / 'src/conf/benderconf.h')
    parser.add_argument('--make', default='make')
    parser.add_argument('--out', type=Path)
    options = parser.parse_args()
    if not __debug__:
        parser.error('Python assertions required; remove -O/PYTHONOPTIMIZE')
    if sys.platform not in ('darwin', 'linux'):
        parser.error('supported native POSIX hosts only; not Windows or cross-RUN')
    if 'BENDER_NATIVE_LEAF_OBSERVE_TEST' in options.cflags:
        parser.error('observer injection is reserved for the isolated seam object')
    if options.out:
        out = options.out.resolve()
        out.mkdir(parents=True, exist_ok=False)
    else:
        out = Path(tempfile.mkdtemp(prefix='pure-fallback-')).resolve()
    print('Pure-fallback artifacts:', out, flush=True)
    env = clean_environment(out)
    cc = shlex.split(options.cc)
    config = options.config.resolve()
    before = input_hashes(config)
    source_inputs = dict(before)
    compiler = Path(shutil.which(cc[0]) or cc[0]).resolve()
    before[str(compiler)] = digest(compiler)
    flags = shlex.split(options.cflags) + ['-std=c99', '-UNDEBUG']
    link = shlex.split(options.ldflags) + shlex.split(options.libs)
    # Same public configured header and internal headers for ALL runtime/fixture
    # translation units. Mode flags follow caller flags, and are checked below.
    include = ['-I' + str(ROOT / 'build'), '-I' + str(ROOT / 'src/core'), '-I' + str(ROOT / 'src/include')]
    run(out, 'configured-source', shlex.split(options.make) + [
        'build/c/bender.c', 'build/bender.h', 'CC=' + options.cc, 'HOSTCC=' + options.cc,
        'CFLAGS=' + options.cflags, 'LDFLAGS=' + options.ldflags,
        'BENDERCONF_HEADER=' + str(options.config.resolve()),
        'BENDER_NO_AMALG=0', 'RUN='], env)
    source = ROOT / 'build/c/bender.c'
    verify_source(source, config)
    verify_hashes(before)
    manifest = {'inputs': before, 'compiler': {'argv': cc, 'path': str(compiler),
                'sha256': digest(compiler)}, 'artifacts': {},
                'flags': flags, 'link': link, 'include': include}
    (out / 'provenance.json').write_text(json.dumps(manifest, indent=2) + '\n')
    seal(out, [source, ROOT / 'build/bender.h', ROOT / 'build/bender'])
    run(out, 'compiler-version', cc + ['--version'], env)
    seal(out, [out / 'compiler-version.out'])
    # Producer CLI uses this same header/config; its emitted artifact is an
    # ordinary CFunction guard (not a mode-specific executor descriptor).
    runtime_source = out / 'runtime.c'
    runtime_source.write_text('#include "' + str(source) + '"\n'
        '#define PURE_FALLBACK_ABI_DEFINE\n#include "'
        + str(ROOT / 'test/native-pure-fallback-abi.h') + '"\n')
    seal(out, [runtime_source])
    producer = None
    for mode in ('off', 'on'):
        enabled = mode == 'on'
        mode_flags = native_mode_flags(flags, enabled)
        abi_mismatch = (
            '!defined(BENDER_NATIVE_EXECUTORS) || defined(BENDER_NO_NATIVE_EXECUTORS)' if enabled
            else 'defined(BENDER_NATIVE_EXECUTORS) || !defined(BENDER_NO_NATIVE_EXECUTORS)'
        )
        abi = out / (mode + '-abi.c')
        abi.write_text('#include "' + str(ROOT / 'test/native-pure-fallback-abi.h') + '"\n'
                       '#include <assert.h>\n#include <stdio.h>\n'
                       f'#if {abi_mismatch}\n#error native ABI mismatch\n#endif\n'
                       '#ifdef BENDER_NATIVE_LEAF_OBSERVE_TEST\n#error production seam enabled\n#endif\n'
                       + 'int main(void) { const size_t local[] = PURE_FALLBACK_ABI_VALUES;\n'
                       + 'for (size_t i=0; i<sizeof(local)/sizeof(*local); i++) {\n'
                       + 'assert(local[i] == pure_fallback_runtime_abi[i]); printf("%zu ", local[i]); }\n'
                       + 'puts("ABI matched"); return 0; }\n')
        seal(out, [abi])
        run(out, mode + '-abi', cc + mode_flags + include + ['-fsyntax-only', abi], env)
        runtime = out / (mode + '-runtime.o')
        run(out, mode + '-runtime-build', cc + mode_flags + include + ['-c', runtime_source, '-o', runtime], env)
        seal(out, [runtime])
        abi_binary = out / (mode + '-abi')
        run(out, mode + '-abi-build', cc + mode_flags + include + [abi, runtime, '-o', abi_binary] + link, env)
        seal(out, [abi_binary])
        run(out, mode + '-abi-check', [abi_binary], env)
        symbols = run(out, mode + '-production-symbols', ['nm', runtime], env)
        if 'bender_native_leaf_observe_test' in symbols:
            raise ValueError('observer injection symbol in production object')
        cli = out / (mode + '-bender')
        run(out, mode + '-cli-build', cc + mode_flags + include + [
            ROOT / 'src/mainclient/shell.c', runtime, '-o', cli] + link, env)
        seal(out, [cli])
        if producer is None:
            result = out / 'producer.json'
            run(out, 'producer', [sys.executable, ROOT / 'test/tier-a-pure-fallback.py',
                '--bender', cli, '--artifacts-parent', out, '--result-file', result], env)
            producer = json.loads(result.read_text())
            seal(out, [result, Path(producer['source']),
                       *(p for p in Path(producer['native']).glob('*') if p.is_file())])
            membership = out / 'membership.json'
            run(out, 'membership', [sys.executable, ROOT / 'test/native-pure-leaf-membership.py',
                cli, out, '--result-file', membership], env)
            member = json.loads(membership.read_text())
            seal(out, [membership, Path(member['source']), Path(member['full_manifest']),
                       Path(member['artifact_root']) / 'native/native-names.txt'])
            run(out, 'rejections', [sys.executable, ROOT / 'test/native-pure-leaf-rejections.py',
                cli, out, json.loads(membership.read_text())['artifact_root']], env)
        native_flag = '-DPURE_NATIVE_C="' + producer['native'] + '/native.c"'
        case_env = dict(env, BENDER_NO_PROFILE='1', BENDER_GC_ARENA='1')
        if enabled:
            case_env['BENDER_NATIVE_EXECUTORS'] = '1'
        for name, fixture in FIXTURES.items():
            binary = out / (mode + '-' + name)
            run(out, mode + '-' + name + '-build', cc + mode_flags + include + [native_flag,
                ROOT / 'test' / fixture, runtime, '-o', binary] + link, env)
            seal(out, [binary])
            if name == 'owned':
                for label, controls in OWNED_CASES:
                    run(out, mode + '-' + label, [binary], dict(case_env, **controls))
            elif name == 'profile':
                for label, controls in (('500', {}), ('strict-warm', {'STRICT_PROFILE': '1'}),
                        ('strict-cold', {'STRICT_PROFILE': '1', 'COLD_STRICT_PROFILE': '1'})):
                    run(out, mode + '-profile-' + label, [binary, producer['source']], dict(case_env, **controls))
            else:
                run(out, mode + '-' + name, [binary] + ([producer['source']] if name == 'wrapper' else []), case_env)
    # Exactly one separate test-seam runtime, never linked into either CLI or
    # production object. Same native-ON ABI as its fixture.
    seam_flags = mode_flags + ['-DBENDER_NATIVE_LEAF_OBSERVE_TEST']
    seam = out / 'observe-runtime.o'
    run(out, 'observe-runtime-build', cc + seam_flags + include + ['-c', source, '-o', seam], env)
    seal(out, [seam])
    binary = out / 'observe-restore'
    run(out, 'observe-restore-build', cc + seam_flags + include + [native_flag,
        ROOT / 'test/native-leaf-observe-restore.c', seam, '-o', binary] + link, env)
    seal(out, [binary])
    run(out, 'observe-restore', [binary, producer['source']], case_env)
    verify_hashes(before)
    if input_hashes(config) != source_inputs:
        raise ValueError('source input set changed during run')
    verify_hashes(json.loads((out / 'provenance.json').read_text())['artifacts'])
    print('Pure-fallback registered fixtures passed (not an asynchronous ev/thread completion proof).')


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode if error.returncode > 0 else 1)
    except (ValueError, OSError, KeyError) as error:
        sys.exit(str(error))
