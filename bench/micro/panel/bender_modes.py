"""AI-authored definitions of the Bender execution configurations measured as separate columns.

One table drives both suites (eight-row builder in langs.py, extended manifest expansion in
extended/suite.py), the results.json "bender_modes" record and the README.

Facts established from the sources (src/mainclient/shell.c, tools/mkimage.ben, src/include/bender-auto-jit.h,
docs/internals/auto-jit.md):
 * "JIT on" = Bender's automatic arm64 tier ("auto-JIT"). It is compiled into the default `make` build
   on arm64 macOS and into every `--aot` image unless the image is built with `--no-jit`.  It is
   on by default; it only specialises hot, fixed-arity straight-line arithmetic leaves (8-32 add/sub/mul,
    <= 8 slots, 256 qualifying entries) that still run in the VM. The separate loop opt-in
    needs a build with DIRECT_JIT_LOOPS=1. Both leave verified AOT-native code in control.
 * `build/bender --no-jit file.ben` forbids executable memory for the whole process (hard off);
   `BENDER_JIT=off` (or 0) is the soft run-time switch of the same tier; BENDER_JIT unset = on.
   `--no-jit` at AOT build time omits the emitter from the image and sets the same hard policy at run time.
 * `--aot` without `--native` builds a plain VM image: the bytecode image is embedded in generated C and
   run by the bytecode VM (no native executors); `-o` makes the CLI compile and link it itself.
"""

# Environment common to every Bender run (single thread, no profiling, no lanes).
# BENDER_NUM_THREADS=1 caps linalg's automatic CPU fan-out (the OMP_NUM_THREADS analogue), so Bender's
# matrix rows run on one core like the other languages.
COMMON_ENV = {'BENDER_NO_PROFILE': '1', 'BENDER_LANES': '0', 'BENDER_ROOT_TURN_REUSE': '1', 'BENDER_NUM_THREADS': '1'}
PGO = 'bender-aot-native-pgo'
COLD_NATIVE = 'bender-aot-native'
LOOP_JIT = 'bender-loop-jit'

# name -> spec.  kind: interp | aot | aot-native.  jit: JIT enabled at run time.
VARIANTS = {
    'bender-interp': dict(
        kind='interp', jit=False,
        desc='bytecode VM from source, JIT hard-disabled (`--no-jit`, BENDER_JIT=off)'),
    'bender-jit': dict(
        kind='interp', jit=True,
        desc='bytecode VM from source with the automatic arm64 JIT (default of build/bender; BENDER_JIT unset)'),
    'bender-aot': dict(
        kind='aot', jit=False,
        desc='plain AOT VM image (no --native), built with --no-jit, run with BENDER_JIT=off'),
    'bender-aot-jit': dict(
        kind='aot', jit=True,
        desc='plain AOT VM image (no --native), JIT emitter included, BENDER_JIT unset'),
    COLD_NATIVE: dict(
        kind='aot-native', jit=False,
        desc='native-executor AOT image (--native), built with --no-jit, run with BENDER_JIT=off (earlier "bender" column)'),
    'bender-aot-native-jit': dict(
        kind='aot-native', jit=True,
        desc='native-executor AOT image (--native), JIT emitter included, BENDER_JIT unset'),
    PGO: dict(
        kind='aot-native-pgo', jit=False,
        desc='native AOT with automatic PGO verified by two evidence runs and exact replay; JIT hard-disabled'),
}
DEFAULT_NAMES = list(VARIANTS)
VARIANTS[LOOP_JIT] = dict(
    kind='interp', jit=True,
    desc='source with the ARM64 direct loop JIT (requires DIRECT_JIT_LOOPS=1)')
NAMES = list(VARIANTS)
ALIASES = {'bender-all': DEFAULT_NAMES, 'bender': ['bender-aot-native']}   # `bender` kept for old command lines


def expand(names):
    """Expand group aliases (bender-all, bender) in a --langs list, preserving order, no duplicates."""
    out = []
    for n in names:
        for m in ALIASES.get(n, [n]):
            if m not in out:
                out.append(m)
    return out


def run_env(name):
    """Run-time env; a None value means the variable is removed from the environment."""
    env = dict(COMMON_ENV)
    env['BENDER_JIT'] = None if VARIANTS[name]['jit'] else 'off'
    env['BENDER_JIT_LOOPS'] = '1' if name == LOOP_JIT else None
    if name in (COLD_NATIVE, PGO):
        env.update(BENDER_AUTO_PGO=None, BENDER_PROFILE=None, BENDER_PROFILE_OUT=None)
    return env


def optimized_command(compiler, source, output, args):
    import os
    import sys
    from pathlib import Path
    return [sys.executable, str(Path(__file__).resolve().parents[2] / 'optimized_build.py'),
            os.environ['BENCH_OPTIMIZED_BACKEND'], compiler, source, output, '', *map(str, args)]


def build_env(name):
    # AI-authored: the full native tier is the default of a plain `make` plus a plain
    # `--aot --native` (no BENDER_NATIVE_EXECUTORS, no NATIVE_EXECUTORS make variable), so the
    # panel measures exactly what users get. Kept as a hook for per-variant build settings.
    return {}


def aot_flags(name):
    v = VARIANTS[name]
    if v['kind'] == 'aot-native-pgo':
        return ['--native', '--no-jit']
    fl = ['--no-auto-pgo']
    if v['kind'] == 'aot-native':
        fl.insert(0, '--native')
    if not v['jit']:
        fl.append('--no-jit')
    return fl


def interp_prefix(name):
    """argv between build/bender and the source file for interpreter variants."""
    return [] if VARIANTS[name]['jit'] else ['--no-jit']
