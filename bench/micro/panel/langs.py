"""AI-authored per-language build/run specs for the eight-row micro panel.

Each builder takes a Ctx and returns (argv, env) or raises Skip (toolchain missing) or
BuildError (toolchain present but build failed). Sources are copied from
bench/micro/upstream/<lang> into <out>/build/<lang>, then patches/<lang>/*.patch are applied.
"""
import glob, os, shutil, subprocess, sys

import bender_modes, chez, pgo

DARWIN = sys.platform == 'darwin'
# Default panel (Fortran is vendored and buildable but only runs when requested).
DEFAULT_LANGS = ['julia', 'c', 'rust', 'zig', 'go', 'swift', 'sbcl', 'chez', 'javascript', 'luajit', 'lua',
                 'python', 'java', 'haxe'] + bender_modes.DEFAULT_NAMES
# Languages with no eight-row port: they run in the extended suite only (plain Lua: the installed 5.5.1).
EXTENDED_ONLY = ['lua']
ALL_LANGS = DEFAULT_LANGS + ['fortran', 'bun', 'deno']
# TODO(windows): no Windows toolchain recipes yet. Linux paths follow the Homebrew defaults
# when the tools are on PATH; adjust OPENBLAS_PREFIX for distro layouts.


class Skip(Exception):
    pass


class BuildError(Exception):
    pass


class Ctx:
    def __init__(self, repo, out, log):
        self.repo, self.out, self.log = repo, out, log
        self.up = os.path.join(repo, 'bench/micro/upstream')
        self.panel = os.path.join(repo, 'bench/micro/panel')
        self.build = os.path.join(out, 'build')
        self.deps = os.path.join(out, 'deps')
        self.spin_bin = os.path.join(out, 'build/spin')
        self.build_bender = True
        self.build_cmds = {}
        self._blas = None

    def tool(self, name):
        p = shutil.which(name)
        if not p:
            raise Skip(f'{name} not found')
        return p

    @property
    def blas(self):
        """(prefix, libdir) of the LP64 OpenBLAS used by C/Fortran/Go/Rust/Swift/Zig."""
        if self._blas is None:
            prefix = os.environ.get('OPENBLAS_PREFIX', '')
            if not prefix and shutil.which('brew'):
                r = subprocess.run(['brew', '--prefix', 'openblas'], capture_output=True, text=True)
                prefix = r.stdout.strip() if r.returncode == 0 else ''
            prefix = prefix or '/usr'
            self._blas = (prefix, os.path.join(prefix, 'lib'))
        return self._blas

    def sh(self, argv, cwd=None, env=None, what='', *, stdin=None, log_path=None):
        e = dict(os.environ)
        e.update(env or {})
        e = {key: value for key, value in e.items() if value is not None}
        self.log(f'  $ {" ".join(map(str, argv))}')
        p = subprocess.run(argv, cwd=cwd, env=e, stdin=stdin, capture_output=True, text=True)
        output = p.stdout + p.stderr
        if log_path is not None:
            log_path.write_text(output)
        if p.returncode:
            receipt = f' (log: {log_path})' if log_path is not None else ''
            raise BuildError(f'{what or argv[0]} failed (rc={p.returncode}){receipt}: {output[-500:]}')
        return output

    def stage(self, lang):
        """Copy upstream sources to the scratch build dir and apply this language's patches."""
        dst = os.path.join(self.build, lang)
        shutil.rmtree(dst, ignore_errors=True)
        shutil.copytree(os.path.join(self.up, lang), dst)
        for pf in sorted(glob.glob(os.path.join(self.panel, 'patches', lang, '*.patch'))):
            self.sh(['patch', '-p1', '-s', '-d', dst, '-i', pf], what=f'patch {os.path.basename(pf)}')
        return dst


def b_c(c):
    cc = c.tool('cc'); src = c.stage('c'); pre, lib = c.blas
    c.sh([os.path.join(c.panel, 'fetch-deps.sh'), c.deps], what='fetch dSFMT')
    exe = os.path.join(src, 'perf')
    c.sh([cc, '-std=c99', '-O2', 'perf.c', '-o', exe, '-I.', '-I' + os.path.join(c.deps, 'dSFMT'),
          '-I' + os.path.join(pre, 'include'), '-L' + lib, '-lopenblas', '-lm', '-lpthread'], cwd=src)
    return [exe], {}


def b_fortran(c):
    fc = c.tool('gfortran'); src = c.stage('fortran'); pre, lib = c.blas
    os.makedirs(os.path.join(src, 'mods'), exist_ok=True)
    exe = os.path.join(src, 'perf')
    c.sh([fc, '-fexternal-blas', '-fblas-matmul-limit=1', '-Jmods', '-O2', 'perf.f90', '-o', exe,
          '-L' + lib, '-lopenblas', '-lm', '-lpthread'], cwd=src)
    return [exe], {}


def b_rust(c):
    cargo = c.tool('cargo'); src = c.stage('rust'); pre, lib = c.blas
    env = {'RUSTFLAGS': f'-L native={lib}', 'PKG_CONFIG_PATH': os.path.join(lib, 'pkgconfig')}
    c.sh([cargo, 'build', '--release', '-q'], cwd=src, env=env)
    return [os.path.join(src, 'target/release/julia-bench')], {}


def b_go(c):
    go = c.tool('go'); src = c.stage('go'); pre, lib = c.blas
    exe = os.path.join(src, 'perf')
    env = {'CGO_LDFLAGS': f'-L{lib} -lopenblas'}  # no CGO_CFLAGS: netlib brings its own cblas.h
    c.sh([go, 'build', '-o', exe, 'perf.go'], cwd=src, env=env)
    return [exe], {}


def b_swift(c):
    sw = c.tool('swift'); src = c.stage('swift'); pre, lib = c.blas
    c.sh([sw, 'build', '-c', 'release', '-Xlinker', '-L' + lib, '-Xlinker', '-lopenblas'], cwd=src)
    return [os.path.join(src, '.build/release/perf')], {}


def b_zig(c):
    c.tool('zig'); pre, lib = c.blas
    out = os.path.join(c.build, 'zig')
    o = c.sh([os.path.join(c.up, 'zig/build.sh'), out], env={'OPENBLAS_PREFIX': pre}, what='zig build')
    return [os.path.join(out, 'zig-perf')], {}


def b_haxe(c):
    c.tool('haxe'); c.tool('clang')
    out = os.path.join(c.build, 'haxe')
    c.sh([os.path.join(c.up, 'haxe/build.sh'), out], what='haxe build')
    return [os.path.join(out, 'haxe-perf')], {}


def b_julia(c):
    return [c.tool('julia'), os.path.join(c.up, 'julia/perf.jl')], {}


def b_sbcl(c):
    return [c.tool('sbcl'), '--noinform', '--non-interactive', '--load', os.path.join(c.up, 'sbcl/perf.lisp')], {}


def b_chez(c):
    try:
        exe = chez.executable()
    except FileNotFoundError as exc:
        raise Skip(str(exc)) from exc
    return [exe, '--optimize-level', '3', '--script', os.path.join(c.up, 'chez/perf.ss')], {}


def b_javascript(c):
    return [c.tool('node'), os.path.join(c.up, 'javascript/perf.js')], {}


def b_bun(c):
    return [c.tool('bun'), 'run', os.path.join(c.up, 'javascript/perf.js')], {}


def b_deno(c):
    deno = c.tool('deno')
    directory = os.path.join(c.build, 'deno')
    os.makedirs(directory, exist_ok=True)
    staged = os.path.join(directory, 'perf.cjs')
    shutil.copyfile(os.path.join(c.up, 'javascript/perf.js'), staged)
    return [deno, 'run', '--no-prompt', '--allow-write=/dev/null', staged], {}


def b_python(c):
    py = c.tool('python3')
    r = subprocess.run([py, '-c', 'import numpy'], capture_output=True)
    if r.returncode:
        raise Skip('python3 without numpy')
    return [py, os.path.join(c.up, 'python/perf.py')], {}


def b_luajit(c):
    lj = c.tool('luajit'); src = c.stage('lua'); pre, lib = c.blas
    c.sh([os.path.join(c.panel, 'fetch-deps.sh'), c.deps], what='fetch lua deps')
    lp = os.path.join(c.deps, 'luapath')
    env = {'LUA_PATH': f'{lp}/?.lua;{lp}/?/init.lua;;', 'DYLD_FALLBACK_LIBRARY_PATH': lib,
           'LD_LIBRARY_PATH': lib}
    return [lj, os.path.join(src, 'perf.lua')], env


def b_java(c):
    mvn = c.tool('mvn'); src = c.stage('java')
    jh = ''
    for cand in (os.environ.get('JAVA_HOME', ''), '/opt/homebrew/opt/openjdk'):
        if cand and os.path.exists(os.path.join(cand, 'bin/java')):
            jh = cand
            break
    java = os.path.join(jh, 'bin/java') if jh else c.tool('java')
    env = {'JAVA_HOME': jh} if jh else {}
    c.sh([mvn, '-q', '-B', 'compile'], cwd=src, env=env)
    cp = os.path.join(src, 'cp.txt')
    c.sh([mvn, '-q', '-B', 'dependency:build-classpath', f'-Dmdep.outputFile={cp}'], cwd=src, env=env)
    classpath = os.path.join(src, 'target/classes') + os.pathsep + open(cp).read().strip()
    # PerfPure (pure-Java EJML linear algebra): jblas ships no arm64 native library.
    return [java, '-XX:+UseSerialGC', '-cp', classpath, 'PerfPure'], env


def _bender_prep(c):
    """Build build/bender once and the ILP64 OpenBLAS adapter; returns (bender, adapter, out_dir)."""
    if getattr(c, '_bender_prep', None):
        return c._bender_prep
    cc = c.tool('cc'); julia = c.tool('julia')
    repo = c.repo
    if c.build_bender:
        c.sh(['make', '-C', repo, '-j2'], what='make bender')
    bender = os.path.join(repo, 'build/bender')
    if not os.path.exists(bender):
        raise BuildError('build/bender missing (run without --no-build-bender)')
    # ILP64 OpenBLAS adapter: the LP64 cblas_dgemm Bender binds, forwarding to the same
    # ILP64 OpenBLAS Julia loads, so both run the same DGEMM.
    jl = c.sh([julia, '--startup-file=no', '-e', 'using OpenBLAS_jll; print(OpenBLAS_jll.libopenblas_path)']).strip().splitlines()[-1]
    ext = 'dylib' if DARWIN else 'so'
    out = os.path.join(c.build, 'bender'); os.makedirs(out, exist_ok=True)
    adapter = os.path.join(out, f'openblas64-adapter.{ext}')
    c.sh([cc, '-shared', '-fPIC', '-O2', '-o', adapter, os.path.join(c.panel, 'openblas64-adapter.c'), jl], what='adapter')
    c._bender_prep = (bender, adapter, out)
    return c._bender_prep


def b_bender_variant(c, name):
    """One Bender execution configuration (see bender_modes.py). Records build commands in c.build_cmds."""
    bender, adapter, out = _bender_prep(c)
    v = bender_modes.VARIANTS[name]
    src = os.path.join(c.up, 'bender/perf.ben')
    env = bender_modes.run_env(name)
    env['BENDER_BLAS_LIB'] = adapter
    if v['kind'] == 'interp':
        cmd = [bender] + bender_modes.interp_prefix(name) + [src]
        c.build_cmds[name] = []
    elif v['kind'] == 'aot-native-pgo':
        try:
            exe, c.build_cmds[name] = pgo.train(
                c, bender=bender, source=src, out=out, executable='perf',
                args=['--pgo-replay'], cwd=os.getcwd(), env=env,
                flags=bender_modes.aot_flags(name), verify=bool,
            )
        except (OSError, pgo.TrainingError) as exc:
            raise BuildError(str(exc)) from exc
        cmd = [exe]
    else:
        exe = os.path.join(out, name + '-perf')
        cmd = [bender, '--aot', src] + bender_modes.aot_flags(name) + ['-o', exe]
        build_env = dict(bender_modes.build_env(name), BENDER_NO_PROFILE='1')
        if name == bender_modes.COLD_NATIVE and os.getenv('BENCH_OPTIMIZED_BACKEND'):
            cmd = bender_modes.optimized_command(bender, src, exe, ['--pgo-replay'])
            build_env['BENDER_BLAS_LIB'] = adapter
        c.sh(cmd, cwd=out, env=build_env, what=f'bender --aot ({name})')
        c.build_cmds[name] = [{'argv': cmd, 'env': build_env, 'cwd': out}]
        cmd = [exe]
    return cmd, env


def b_lua(c):
    return [c.tool('lua')], {}   # extended suite only; the entries are run through the manifest


BUILDERS = {'lua': b_lua, 'c': b_c, 'fortran': b_fortran, 'rust': b_rust, 'go': b_go, 'swift': b_swift, 'zig': b_zig,
            'haxe': b_haxe, 'julia': b_julia, 'sbcl': b_sbcl, 'chez': b_chez, 'javascript': b_javascript,
            'python': b_python, 'luajit': b_luajit, 'java': b_java, 'bun': b_bun, 'deno': b_deno}
for _n in bender_modes.NAMES:
    BUILDERS[_n] = (lambda n: lambda c: b_bender_variant(c, n))(_n)

VERSION_CMDS = {'c': ['cc', '--version'], 'fortran': ['gfortran', '--version'], 'rust': ['rustc', '--version'],
                'go': ['go', 'version'], 'swift': ['swift', '--version'], 'zig': ['zig', 'version'],
                'haxe': ['haxe', '--version'], 'julia': ['julia', '--version'], 'sbcl': ['sbcl', '--version'],
                'javascript': ['node', '--version'], 'bun': ['bun', '--version'], 'deno': ['deno', '--version'],
                'python': ['python3', '--version'],
                'luajit': ['luajit', '-v'], 'lua': ['lua', '-v'], 'java': ['java', '-version']}


def version(lang, repo, run_cmd=None):
    if lang.startswith('bender'):
        r = subprocess.run(['git', '-C', repo, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True)
        return 'bender (repo build) ' + r.stdout.strip() + (f' [{lang}]' if lang != 'bender' else '')
    cmd = list(VERSION_CMDS.get(lang) or [])
    if lang == 'chez':
        try:
            cmd = [run_cmd[0] if run_cmd else chez.executable(), '--version']
        except FileNotFoundError:
            return None
    if lang == 'java':
        jh = os.environ.get('JAVA_HOME', '')
        for cand in (jh, '/opt/homebrew/opt/openjdk'):
            if cand and os.path.exists(os.path.join(cand, 'bin/java')):
                cmd = [os.path.join(cand, 'bin/java'), '-version']
                break
    if not cmd or not (shutil.which(cmd[0]) or os.path.exists(cmd[0])):
        return None
    p = subprocess.run(cmd, capture_output=True, text=True)
    txt = (p.stdout + p.stderr).strip().splitlines()
    return txt[0] if txt else None
