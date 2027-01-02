"""Offline numeric WPO + shared feedback for catalog AOT builds.

AI-authored by OpenAI GPT-6.3 Astra. This program is never on a timed path.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

PASSES = """TVEC_BOUNDS NEST DIRECT STATE UNBOXED RECURSIVE SCALAR SPEC GUARDED_CALLS
CALL_ABI TABLE_HIT SLICE_HIT I32_WRITERS AOT_MACHINE AOT_RECOVERY MACHINE_CAPTURES
MACHINE_RANGES MACHINE_EDGE_FACTS MACHINE_RECOVERY_COPIES MACHINE_ARM64_FAST
MACHINE_NAN_CHAIN MACHINE_DOUBLE NONNEGATIVE_RANGES UNSIGNED_REM STATE_U32
INDUCTION ARRAY_INDUCTION NESTED_INDUCTION NESTED_SHADOW F64_FLOW S32_FLOW
MACHINE_PREDICATES GLOBAL_PREDICATES MACHINE_I32 GLOBAL_I32 LOCAL_NUMBERS
LOOP_NUMBERS LOCAL_STRIPS GLOBAL_ARRAYS ARRAY_REUSE ARRAY_REUSE_ENTRY""".split()


def settings(backend):
    if backend not in ('c', 'direct'):
        raise ValueError('expected c or direct')
    return {'BENDER_WPO_' + k: '1' for k in PASSES} | {'BENDER_WPO_BUDGET': '256'}


def build(backend, compiler, source, output, stdin, *args, production_defaults=False):
    flags = {} if production_defaults else settings(backend)
    source, output = Path(source).resolve(), Path(output).absolute()
    folder = output.with_name(output.name + '.optimization')
    folder.mkdir()
    cache = folder / 'cache'
    env = {k: v for k, v in os.environ.items() if not k.startswith(
        ('BENDER_WPO_', 'BENDER_PROFILE', 'BENDER_AUTO_PGO', 'BENDER_JIT', 'JANET_'))}
    env.pop('BENDER_NO_PROFILE', None)
    env.update(XDG_CACHE_HOME=str(cache), BENDER_AUTO_PGO_MIN_CALLS='1', BENDER_AUTO_PGO_MIN_MS='0',
               BENDER_TOOLS=str(Path(compiler).resolve().parents[1] / 'tools'))
    receipt = dict(backend=backend, source=str(source), source_sha256=sha(source),
                   flags=flags, training_stdin_sha256=sha(Path(stdin)) if stdin else None,
                   commands=[], profile_accepted=False)

    def save():
        (folder / 'build.json').write_text(json.dumps(receipt, indent=2) + '\n')

    def run(label, cmd, extra, data=b''):
        receipt['commands'].append(list(map(str, cmd)))
        save()
        result = subprocess.run(cmd, env={**env, **extra}, capture_output=True,
                                input=data, timeout=600)
        (folder / (label + '.log')).write_bytes(result.stderr)
        if result.returncode:
            raise RuntimeError(f'{label}: {result.stderr[-600:]!r}')
        return result

    common = [compiler, 'build', source, '--no-incremental']
    # Preserve the catalog invocation and match the Game session's exact argument order.
    if not production_defaults:
        common.insert(3, '--shared-pgo')
    feedback = ['--shared-pgo'] if production_defaults else []
    dev = folder / 'training'
    run('dev', [*common, '--dev', *feedback, '-o', dev], {})
    training = run('train', [dev, *args], {'BENDER_JIT': 'off'},
                   Path(stdin).read_bytes() if stdin else b'')
    receipt['training_stdout_sha256'] = hashlib.sha256(training.stdout).hexdigest()
    prod = run('production', [*common, '--production', '--backend', backend,
                              '--no-jit', *feedback, '-o', output], flags)
    log = prod.stdout + prod.stderr
    (folder / 'production.log').write_bytes(log)
    profiles = list((cache / 'bender/pgo').glob('wpo-*.jdn'))
    accepted = re.findall(rb'WPO feedback accepted (\S+)', log)
    receipt.update(profile_accepted=len(profiles) == 1 and accepted == [profiles[0].name.encode()],
                   binary_sha256=sha(output),
                   direct_object=Path(str(output)+'-native/native-arm64.o').is_file())
    if receipt['profile_accepted']:
        receipt['ranking'] = 'shared feedback'
    elif not accepted and stdin and b'non-replayable workload' in log:
        receipt['ranking'] = 'static: stdin profile rejected'
    elif not accepted and re.search(rb'^native-lib 0 kernels ', log, re.M):
        receipt['ranking'] = 'static: zero native kernels'
    save()
    if 'ranking' not in receipt:
        raise RuntimeError(f'no matching profile accepted; see {folder}')
    if args == ('--pgo-replay',):
        check = run('replay', [output, *args], {'BENDER_NO_PROFILE': '1'})
        if not training.stdout or check.stdout != training.stdout:
            raise RuntimeError('warm benchmark replay disagrees with training')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


if __name__ == '__main__':
    defaults = sys.argv[1:2] == ['--production-defaults']
    build(*sys.argv[2 if defaults else 1:], production_defaults=defaults)
