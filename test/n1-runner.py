#!/usr/bin/env python3
"""AI-authored focused N1 runner. Private C0 generation, explicit N1 provenance.

No installed archives or arbitrary N1_CLI/N1_RUNTIME are accepted. All failed
attempts remain in their output roots. prepare/execute split exists so negatives
exercise the same checks as the ordinary runner, not a mock verifier.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('c0_source', ROOT / 'test/c0-fixture-source.py')
c0 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(c0)
# Keep exact effective flags in existing provenance; C0 applies these to its
# runtime AND CLI link, and execute applies them to fixture compile/link.
FLAGS = (shlex.split(os.environ.get('N1_TEST_CFLAGS', '-O1 -g -ffp-contract=off'))
         + shlex.split(os.environ.get('N1_TEST_LDFLAGS', ''))
         + ['-UNDEBUG', '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_NATIVE_RETIRE_CENSUS=1'])
BASE = ['-std=c99', '-Isrc/include', '-Isrc/conf', '-Isrc/core']
N1_INPUTS = ['test/n1-runner.py', 'test/n1-runner-negative.py',
             'test/suite-native-length.sh', 'test/native-length-emit.ben',
             'test/native-length-differential.ben', 'test/c/test-native-length.c',
             'test/c/test-native-length-differential.c']
ENV = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER_', 'JANET_'))
       and k not in ('CFLAGS', 'CPPFLAGS', 'CXXFLAGS', 'LDFLAGS', 'CPATH',
                     'C_INCLUDE_PATH', 'CPLUS_INCLUDE_PATH', 'LIBRARY_PATH',
                     'SDKROOT', 'MACOSX_DEPLOYMENT_TARGET')}
ENV.update(BENDER_NO_PROFILE='1', BENDER_LANES='0')


def private_cache(out):
    # Isolate all writable compiler/runtime state BEFORE C0 bootstrap.
    for key, folder in (('XDG_CACHE_HOME', 'cache'), ('BENDER_AOT_TEST_ROOT', 'aot'),
                        ('TMPDIR', 'tmp')):
        path = out / folder
        path.mkdir(exist_ok=True)
        ENV[key] = str(path)


def effective_environment():
    return {k: ENV[k] for k in ('PATH', 'BENDER_NO_PROFILE', 'BENDER_LANES', 'XDG_CACHE_HOME', 'BENDER_AOT_TEST_ROOT', 'TMPDIR') if k in ENV}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + '\n')


def inputs():
    return dict(c0.inputs(ROOT), **{p: digest(ROOT / p) for p in N1_INPUTS})


def compiler(command):
    argv = shlex.split(command)
    executable = Path(shutil.which(argv[0]) or argv[0]).resolve()
    return {'argv': argv, 'executable': str(executable), 'sha256': digest(executable),
            'version': subprocess.check_output(argv + ['--version'], env=ENV, text=True)}


def run(out, name, argv):
    records_path = out / 'commands.json'
    records = json.loads(records_path.read_text()) if records_path.exists() else []
    record = {'name': name, 'argv': [str(x) for x in argv], 'cwd': str(ROOT),
              'executable_sha256': digest(Path(shutil.which(str(argv[0])) or argv[0]).resolve()),
              'environment': effective_environment(), 'inherited_compile_flags': 'cleared'}
    records.append(record)
    save(records_path, records)  # record exact attempted command even if it fails
    with (out / (name + '.out')).open('wb') as stdout, (out / (name + '.err')).open('wb') as stderr:
        result = subprocess.run(record['argv'], cwd=ROOT, env=ENV, stdout=stdout, stderr=stderr)
    record['exit'] = result.returncode
    save(records_path, records)
    if result.returncode:
        raise subprocess.CalledProcessError(result.returncode, argv)


def fresh(path, prefix):
    if path is None:
        (ROOT / 'tmp').mkdir(exist_ok=True)
        return Path(tempfile.mkdtemp(prefix=prefix, dir=ROOT / 'tmp')).resolve()
    path = path.resolve()
    path.mkdir(parents=True, exist_ok=False)
    return path


def generate(out, cc):
    private_cache(out)
    before = inputs()
    identity = compiler(cc)
    # Reuse C0's current-source bootstrap/amalgamation rather than build/c.
    # Record its exact commands as well as the C0 manifest.
    old_run = c0.run
    def recorded(command, log, cwd=ROOT, stdout=None):
        records = json.loads((out / 'generation-commands.json').read_text()) if (out / 'generation-commands.json').exists() else []
        records.append({'argv': command, 'cwd': str(cwd), 'environment': effective_environment(),
                        'executable_sha256': digest(Path(shutil.which(command[0]) or command[0]).resolve())})
        save(out / 'generation-commands.json', records)
        with log.open('ab') as stream:
            subprocess.run(command, cwd=cwd, env=ENV, stdout=stdout or stream, stderr=stream, check=True)
    c0.run = recorded
    try:
        c0.generate(out, cc, FLAGS)
    finally:
        c0.run = old_run
    abi = out / 'abi.c'
    abi.write_text('#include "state.h"\n#include "fiber.h"\n#include <stdio.h>\nint main(void){printf("Bender=%zu FuncDef=%zu NativeCode=%zu Fiber=%zu native=1 retire=1\\n",sizeof(Bender),sizeof(BenderFuncDef),sizeof(BenderNativeCode),sizeof(BenderFiber));return 0;}\n')
    run(out, 'abi-build', identity['argv'] + BASE + FLAGS + [abi, '-o', out / 'abi'])
    run(out, 'abi', [out / 'abi'])
    if before != inputs():
        raise ValueError('N1 source changed during generation')
    manifest = {'version': 1, 'inputs': before, 'compiler': identity, 'flags': FLAGS,
                'abi': (out / 'abi.out').read_text(),
                'generated': {p: digest(out / p) for p in ('provenance.json', 'bootstrap', 'bender.c', 'runtime.o', 'bender', 'abi.c', 'abi', 'abi.out', 'generation-commands.json')}}
    save(out / 'n1-provenance.json', manifest)
    verify_source(out)


def verify_source(source):
    manifest = json.loads((source / 'n1-provenance.json').read_text())
    if manifest['inputs'] != inputs():
        raise ValueError('N1 source/header/config/test hash mismatch')
    if manifest['flags'] != FLAGS or manifest['compiler'] != compiler(shlex.join(manifest['compiler']['argv'])):
        raise ValueError('N1 compiler/version/effective flags mismatch')
    c0.verify(ROOT, source)
    for name, expected in manifest['generated'].items():
        if digest(source / name) != expected:
            raise ValueError('N1 runtime/generated hash mismatch: ' + name)
    return manifest


def prepare(source, out, cc):
    private_cache(out)
    verify_source(source)
    before = inputs()
    run(out, 'emit', [source / 'bender', 'test/native-length-emit.ben', out / 'length.c'])
    if before != inputs():
        raise ValueError('N1 inputs changed during emission')
    (out / 'length.c').chmod(0o444)
    manifest = {'source': str(source), 'source_manifest': digest(source / 'n1-provenance.json'),
                'inputs': before, 'generated': {'length.c': digest(out / 'length.c')},
                'compiler': compiler(cc), 'base': BASE, 'flags': FLAGS}
    save(out / 'prepared.json', manifest)


def verify_prepared(out):
    manifest = json.loads((out / 'prepared.json').read_text())
    source = Path(manifest['source'])
    verify_source(source)
    if digest(source / 'n1-provenance.json') != manifest['source_manifest'] or inputs() != manifest['inputs']:
        raise ValueError('N1 prepared source/input hash mismatch')
    for name, expected in manifest['generated'].items():
        if digest(out / name) != expected:
            raise ValueError('N1 prepared generated hash mismatch: ' + name)
    if manifest['flags'] != FLAGS or manifest['base'] != BASE or manifest['compiler'] != compiler(shlex.join(manifest['compiler']['argv'])):
        raise ValueError('N1 prepared compiler/flags mismatch')
    return manifest


def execute(out):
    private_cache(out)
    for fixture in ('native-length', 'native-length-differential'):
        manifest = verify_prepared(out)
        source = Path(manifest['source'])
        binary = out / fixture
        if binary.exists():
            raise ValueError('N1 refuses previously compiled fixture: ' + fixture)
        argv = manifest['compiler']['argv'] + BASE + FLAGS + [
            '-DNATIVE_LENGTH_C="' + str(out / 'length.c') + '"',
            'test/c/test-' + fixture + '.c', str(source / 'runtime.o'),
            '-lm', '-lpthread', '-ldl', '-o', str(binary)]
        run(out, fixture + '-build', argv)
        binary_hash = digest(binary)
        save(out / (fixture + '-binary.json'), {'sha256': binary_hash, 'argv': [str(binary)]})
        verify_prepared(out)  # immutable C, input tests and runtime rechecked before execution
        if digest(binary) != binary_hash:
            raise ValueError('N1 executable hash mismatch')
        run(out, fixture, [binary])
        print((out / (fixture + '.out')).read_text(), end='')


def main():
    if not __debug__:
        raise ValueError('Python assertions required; remove -O/PYTHONOPTIMIZE')
    if sys.platform not in ('darwin', 'linux'):
        raise ValueError('N1 requires a supported native POSIX host, not Windows/cross-RUN')
    parser = argparse.ArgumentParser()
    parser.add_argument('action', choices=('generate', 'prepare', 'execute', 'run', 'verify'))
    parser.add_argument('--source', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    if os.environ.get('N1_CLI') or os.environ.get('N1_RUNTIME'):
        raise ValueError('N1_CLI/N1_RUNTIME unsupported: use verified N1_SOURCE')
    cc = os.environ.get('CC', 'cc')
    if args.action == 'generate':
        out = fresh(args.out, 'n1-source-')
        print(out, flush=True)
        generate(out, cc)
    elif args.action == 'verify':
        verify_source(args.source.resolve())
    elif args.action == 'execute':
        execute(args.out.resolve())
    else:
        out = fresh(args.out, 'n1-focused-')
        print(out, flush=True)
        source = args.source.resolve() if args.source else out / 'source'
        if not args.source:
            source.mkdir()
            generate(source, cc)
        prepare(source, out, cc)
        if args.action == 'run':
            execute(out)


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode if error.returncode > 0 else 1)
    except (ValueError, OSError, KeyError) as error:
        sys.exit(str(error))
