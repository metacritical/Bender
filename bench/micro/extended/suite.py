"""AI-authored (agent-generated) extended-suite plug-in for the micro panel (bench/micro/panel/run.py).

Loaded by `bench-all --suites extended`; the panel calls `run(ctx)` and stores the returned dict under
results.json["suites"]["extended"] and prints/writes the returned markdown.

Eleven benchmarks (binarytrees, merkletrees, nbody, spectral-norm, fannkuch-redux, nsieve, lru,
coro-prime-sieve, json-serde, sha256, opensimplex) x many languages, described in manifest.json
(placeholders {repo} {ext} {out} {src} {bin} {args} {bender} ...).  For every requested language
whose toolchain exists the suite builds each entry, does an untimed check-size run that is verified
against the expected output, then runs rotating blocks (starting language rotates, odd blocks
reversed) at the bench size, single-threaded, each process preceded by the panel's warm-up spin.
Wall time and peak RSS (wait4 ru_maxrss) come from the panel's measure.run_once.  Output that does
not match the expected output invalidates the sample.  Entries with single_thread=false run only with
--include-mt.  --smoke runs one check-size pass (a build/verify check, not a measurement).
"""
import hashlib, json, math, os, re, shlex, shutil, statistics, subprocess, sys, time
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'panel'))
import bender_modes, pgo, ruby_native  # noqa: E402
from langs import BuildError, Skip  # noqa: E402
from bench_workers import ordered

EXT = os.path.dirname(os.path.abspath(__file__))

# panel language name -> manifest language keys
LANG_KEYS = {'c': ['c'], 'rust': ['rust'], 'zig': ['zig'], 'go': ['go'], 'swift': ['swift'], 'sbcl': ['sbcl'],
             'javascript': ['js'], 'luajit': ['luajit'], 'lua': ['lua'], 'python': ['python'], 'java': ['java'],
             'julia': ['julia'], 'haxe': ['haxe_hlc', 'haxe_hl'], 'fortran': ['fortran']}
LANG_KEYS.update({n: [n] for n in bender_modes.NAMES})
LANG_KEYS.update({n: [n] for n in ruby_native.PEERS})
JS_PEERS = ('bun', 'deno')
LANG_KEYS.update({n: [n] for n in JS_PEERS})
KEY_LABEL = {'js': 'javascript', 'haxe_hlc': 'haxe', 'haxe_hl': 'haxe-jit'}   # column label per manifest key
KEY_PANEL = {k: p for p, ks in LANG_KEYS.items() for k in ks}


def peer_entries(man, repo):
    game_rows = {'binarytrees': 'binary-trees', 'nbody': 'nbody',
                 'spectral-norm': 'spectralnorm', 'fannkuch-redux': 'fannkuch'}
    for benchmark, rule in man['benchmarks'].items():
        for name in ruby_native.PEERS:
            jank = name == 'clojurenative'
            folder, ext = ('clojurenative', 'jank') if jank else ('ruby', 'rb')
            if benchmark in game_rows:
                source = Path(repo) / 'bench/benchmarksgame/ports' / folder / f'{game_rows[benchmark]}.{ext}'
            else:
                source = Path(EXT) / benchmark / folder / f'main.{ext}'
            cwd = Path(EXT) / benchmark / rule['cwd'] if 'cwd' in rule else '{out}'
            yield dict(id=f'{benchmark}/{name}', benchmark=benchmark, lang=name,
                       src_dir='.', srcs=str(source), cwd=str(cwd), env={},
                       check_override='md5-lines' if benchmark == 'json-serde' else None)


def js_peer_entries(man):
    """Use the existing JS sources from the Node arm in compatible runtimes."""
    for entry in man['entries']:
        if entry['lang'] == 'js':
            for peer in JS_PEERS:
                yield dict(entry, lang=peer, id=f'{entry["benchmark"]}/{peer}')


def expand_bender(man):
    """Replace each template entry with lang 'bender' by one entry per Bender variant (bender_modes.VARIANTS).
    Returns {variant: {build, run, env}} command templates for results.json."""
    new, cmds = [], {}
    for e in man['entries']:
        if e['lang'] != 'bender':
            new.append(e)
            continue
        for n in bender_modes.NAMES:
            v = bender_modes.VARIANTS[n]
            d = dict(e, lang=n, id=f"{e['benchmark']}/{n}")
            d['note'] = f'{n}: {v["desc"]}'
            flags = ' '.join(bender_modes.aot_flags(n))
            if v['kind'] == 'interp':
                d['build'] = []
                d['run'] = '{bender}/build/bender ' + ''.join(a + ' ' for a in bender_modes.interp_prefix(n)) + '{srcs} {args}'
            elif n in (bender_modes.COLD_NATIVE, bender_modes.PGO):
                d['build'] = [f'{{bender}}/build/bender --aot {{srcs}} {flags} -o {{bin}}']
                d['run'] = '{bin} {args}'
            elif v['kind'] == 'aot':
                d['build'] = [f'(builtin cd {{bender}} && BENDER_TOOLS={{bender}}/tools ./build/bender --aot {{srcs}} {flags} -o {{bin}})']
                d['run'] = '{bin} {args}'
            else:
                d['build'] = [f'(builtin cd {{bender}} && BENDER_TOOLS={{bender}}/tools ./build/bender --aot {{srcs}} {flags} -c -o {{out}}/img)',
                              e['build'][1]]
                d['run'] = '{bin} {args}'
            d['bender_env'] = bender_modes.run_env(n)
            new.append(d)
            cmds[n] = {'build': d['build'], 'run': d['run'], 'env': {**e['env'], **d['bender_env']}}
    man['entries'] = new
    return cmds


def label(key):
    return KEY_LABEL.get(key, key)


class X:
    """Placeholder substitution + per-entry paths."""

    def __init__(self, ctx, man, out_root):
        self.man, self.ctx = man, ctx
        self.vars = {'repo': ctx.repo, 'ext': EXT, 'out_root': out_root}
        self.vars.update(man['vars'])
        self.vars['bender'] = ctx.repo
        for k in list(self.vars):                      # EXT_<NAME> env overrides (EXT_JAVA_HOME, EXT_HL, ...)
            if 'EXT_' + k.upper() in os.environ:
                self.vars[k] = os.environ['EXT_' + k.upper()]
        if not os.path.exists(self.sub('{hl}')) and shutil.which('hl'):
            self.vars['hl'] = shutil.which('hl')
        for _ in range(3):
            for k in list(self.vars):
                self.vars[k] = self.sub(self.vars[k])

    def sub(self, s, **kw):
        d = dict(self.vars); d.update(kw)
        for _ in range(3):
            s = re.sub(r'\{(\w+)\}', lambda m: str(d.get(m.group(1), m.group(0))), s)
        return s

    def ev(self, e):
        out = os.path.join(self.vars['out_root'], e['benchmark'], e['lang'])
        src = os.path.join(EXT, e['src_dir'])
        return dict(out=out, src=src, bin=os.path.join(out, 'app'), srcs=self.sub(e['srcs'], src=src, out=out))


def _version(ctx, lang):
    m = sys.modules.get('langs')
    try:
        return m.version(lang, ctx.repo) if m else None
    except Exception:
        return None


def tool_missing(x, key):
    """Return a reason string if the toolchain for manifest language `key` is not available."""
    need = {'c': ['cc'], 'rust': ['cargo'], 'zig': ['zig'], 'go': ['go'], 'swift': ['swiftc'], 'sbcl': ['sbcl'],
            'js': ['node'], 'luajit': ['luajit'], 'lua': ['lua'], 'python': ['python3'], 'julia': ['julia'],
            'haxe_hlc': ['haxe', 'cc'], 'haxe_hl': ['haxe'], 'fortran': ['gfortran'], 'java': [],
            'bun': ['bun'], 'deno': ['deno']}.get(key, [])
    for t in need:
        if not shutil.which(t):
            return f'{t} not found'
    if key == 'java' and not os.path.exists(x.sub('{java_home}/bin/javac')) and not shutil.which('javac'):
        return 'JDK (javac) not found'
    if key in ('haxe_hlc', 'haxe_hl') and not os.path.isdir(x.sub('{haxelib}/hashlink')):
        return 'haxelib hashlink not installed (setup step failed?)'
    if key == 'haxe_hlc' and not os.path.exists(x.sub('{hl_include}/hl.h')):
        return 'hl.h not found (install HashLink / set EXT_HL_INCLUDE)'
    if key == 'haxe_hl' and not os.path.exists(x.sub('{hl}')):
        return 'hl VM not built (run with --build-hl; HashLink is built from source)'
    if key.startswith('bender') and not os.path.exists(x.sub('{bender}/build/bender')):
        return 'build/bender missing'
    return None


def verify(man, e, size, stdout):
    b = man['benchmarks'][e['benchmark']]
    with open(os.path.join(EXT, b['expected'][size]), encoding='utf-8') as expected:
        want = expected.read()
    kind = e.get('check_override') or b['cmp']
    if kind == 'md5-lines':
        raw = stdout.encode('utf-8').split(b'\n')
        return (len(raw) == 3 and raw[-1] == b''
                and '\n'.join(hashlib.md5(l).hexdigest() for l in raw[:2]) + '\n' == want)
    if kind == 'numeric':
        gl, wl = stdout.split(), want.split()
        if len(gl) != len(wl):
            return False
        for g, w in zip(gl, wl):
            try:
                if not abs(float(g) - float(w)) <= b.get('tol', 1e-9):
                    return False
            except ValueError:
                if g != w:
                    return False
        return True
    return stdout == want


def geomean(xs):
    xs = [x for x in xs if x and x > 0]
    return math.exp(sum(map(math.log, xs)) / len(xs)) if xs else None


def tables(med, benches, cols, smoke, analyze=None):
    def f(v, kind):
        if v is None:
            return '-'
        return ('%.0f' % v if v >= 100 else '%.1f' % v if v >= 10 else '%.2f' % v) if kind == 'ms' else '%.1f' % v

    def tab(title, kind):
        out = [f'### {title}', '', '| benchmark | ' + ' | '.join(cols) + ' |', '|---|' + '---:|' * len(cols)]
        for b in benches:
            out.append(f'| {b} | ' + ' | '.join(f(med[kind].get((b, c)), kind) for c in cols) + ' |')
        return out + ['']

    size = 'check size, one pass: a build/verify check, NOT a measurement' if smoke else 'bench size'
    lines = [tag for tag in tab(f'Extended suite: wall time (ms, median of valid samples; {size})', 'ms')]
    lines += tab('Extended suite: peak RSS (MiB, median; whole process incl. runtime)', 'rss')
    for ref in ('c', 'julia'):
        if ref not in cols:
            continue
        lines += [f'### Extended suite: time ratio to {ref} (<1 faster; geomean over the benchmarks both ran)', '',
                  '| benchmark | ' + ' | '.join(cols) + ' |', '|---|' + '---:|' * len(cols)]
        gm = {c: [] for c in cols}
        for b in benches:
            r0, row = med['ms'].get((b, ref)), []
            for c in cols:
                v = med['ms'].get((b, c))
                if v and r0:
                    row.append('%.2f' % (v / r0)); gm[c].append(v / r0)
                else:
                    row.append('-')
            lines.append(f'| {b} | ' + ' | '.join(row) + ' |')
        lines += ['| **geomean** | ' + ' | '.join(('%.2f' % geomean(gm[c])) if gm[c] else '-' for c in cols) + ' |', '']
    for ref in ('c', 'julia'):
        if ref not in cols:
            continue
        lines += [f'### Extended suite: peak RSS ratio to {ref}', '', '| benchmark | ' + ' | '.join(cols) + ' |',
                  '|---|' + '---:|' * len(cols)]
        gm = {c: [] for c in cols}
        for b in benches:
            r0, row = med['rss'].get((b, ref)), []
            for c in cols:
                v = med['rss'].get((b, c))
                if v and r0:
                    row.append('%.2f' % (v / r0)); gm[c].append(v / r0)
                else:
                    row.append('-')
            lines.append(f'| {b} | ' + ' | '.join(row) + ' |')
        lines += ['| **geomean** | ' + ' | '.join(('%.2f' % geomean(gm[c])) if gm[c] else '-' for c in cols) + ' |', '']
    if analyze:
        lines += analyze.modes_table('Extended suite', lambda b, c: med['ms'].get((b, c)), benches, cols)
    return lines


def run(ctx):
    log, M = ctx.log, ctx.measure
    with open(os.path.join(EXT, 'manifest.json')) as manifest:
        man = json.load(manifest)
    bender_cmds = expand_bender(man)
    man['entries'].extend((*peer_entries(man, ctx.repo), *js_peer_entries(man)))
    out_root = os.path.join(ctx.out, 'extended')
    os.makedirs(out_root, exist_ok=True)
    x = X(ctx, man, out_root)
    include_mt = getattr(ctx, 'include_mt', False)
    spin_bin = None if ctx.smoke else ctx.spin_bin
    if spin_bin and not os.path.exists(spin_bin) and shutil.which('cc'):
        os.makedirs(os.path.dirname(spin_bin), exist_ok=True)
        subprocess.run(['cc', '-O2', '-o', spin_bin, os.path.join(ctx.panel, 'spin.c')], check=True)
    wanted = [l for l in ctx.langs if l in LANG_KEYS]
    keys = [k for l in wanted for k in LANG_KEYS[l]]
    status, versions, notes = {}, {}, []
    # setup: haxelib hashlink (light); the HL/JIT `hl` build only on request
    if any(k.startswith('haxe') for k in keys) and shutil.which('haxe'):
        cmd = x.sub(man['setup'][0])
        log(f'[ext] setup: {cmd}')
        subprocess.run(['/bin/bash', '-c', cmd], capture_output=True)
        if 'haxe_hl' in keys and (getattr(ctx, 'build_hl', False) or os.environ.get('BENDER_EXT_BUILD_HL') == '1'):
            cmd = x.sub(man['setup'][1])
            log(f'[ext] setup (builds HashLink hl from source): {cmd}')
            subprocess.run(['/bin/bash', '-c', cmd])
            x.vars['hl'] = x.sub('{hl}')
    make_error = None
    if any(l.startswith('bender') for l in wanted) and getattr(ctx, 'build_bender', True):
        log('[ext] make -C repo (default build; no-op when up to date)')
        r = subprocess.run(['make', '-C', ctx.repo, '-j2'], capture_output=True, text=True)
        if r.returncode:
            make_error = 'bender make failed: ' + (r.stdout + r.stderr)[-300:]
            notes.append(make_error)
    ents = [e for e in man['entries'] if e['lang'] in keys and (include_mt or e.get('single_thread', True))]
    skipped_mt = [e['id'] for e in man['entries'] if e['lang'] in keys and not e.get('single_thread', True) and not include_mt]
    live, native_argv, training, peer_tools, peer_builds = [], {}, {}, {}, {}
    size = 'check' if ctx.smoke else 'bench'

    def run_env(e, v):
        env = {k: x.sub(val, **v) for k, val in e['env'].items()}
        if e['lang'] in peer_tools:
            env.update(peer_tools[e['lang']][2])
        env.update(e.get('bender_env', {}))
        return env

    for k in keys:
        if k in ruby_native.PEERS:
            try:
                tool = ruby_native.tool_setup(ctx, k)
                _, version_cmd, env, _, _ = tool
                probe = ruby_native.capture(version_cmd, env, out_root, 30)
                if probe['rc'] != 0 or not probe['stdout'].strip():
                    raise BuildError(f'version/mode probe rejected (rc={probe["rc"]})')
                peer_tools[k] = tool
                versions[k] = probe['stdout'].strip()
                status[k] = 'ok'
            except (Skip, BuildError) as exc:
                status[k] = f'skipped: {exc}'
            continue
        why = (make_error if k == bender_modes.PGO else None) or tool_missing(x, k)
        if why:
            status[label(k)] = f'skipped: {why}'
            log(f'[ext] {label(k)} skipped: {why}')
            continue
        status[label(k)] = 'ok'
        versions[label(k)] = _version(ctx, KEY_PANEL[k])
    jobs = getattr(ctx, 'jobs', 1)

    def build_entry(e):
        if status.get(label(e['lang'])) != 'ok':
            return
        if e.get('disabled'):
            status[e['id']] = 'disabled: ' + e['disabled']
            return
        v = x.ev(e)
        # Keep the private PGO receipts across runs in the same panel directory.
        if e['lang'] != bender_modes.PGO:
            shutil.rmtree(v['out'], ignore_errors=True)
        os.makedirs(v['out'], exist_ok=True)
        log(f'[ext] build {e["id"]}')
        err = None
        if e['lang'] in JS_PEERS:
            if e['lang'] == 'bun':
                native_argv[e['id']] = ['bun', 'run', v['srcs']]
            else:
                staged = os.path.join(v['out'], 'app.cjs')
                shutil.copyfile(v['srcs'], staged)
                native_argv[e['id']] = ['deno', 'run', '--no-prompt',
                                        '--allow-read=' + x.sub(e['cwd'], **v), staged]
        elif e['lang'] in peer_tools:
            source = Path(v['srcs'])
            if not source.is_file():
                status[e['id']] = 'port unavailable'
                return
            exe, build = ruby_native.peer_program(peer_tools[e['lang']], source, Path(v['out']))
            if build is not None:
                peer_builds[e['id']] = build
                if not build['ok']:
                    err = f'build failed (rc={build["rc"]}); see {build["log"]}'
            native_argv[e['id']] = exe
        elif e['lang'] in (bender_modes.COLD_NATIVE, bender_modes.PGO):
            bender = x.sub('{bender}/build/bender')
            cwd = x.sub(e['cwd'], **v)
            env = run_env(e, v)
            flags = bender_modes.aot_flags(e['lang'])
            build_env = {**env, 'BENDER_TOOLS': x.sub('{bender}/tools')}
            try:
                if e['lang'] == bender_modes.PGO:
                    def output_ok(stdout):
                        return verify(man, e, size, stdout.decode('utf-8'))

                    exe, workflow = pgo.train(
                        ctx, bender=bender, source=v['srcs'], out=v['out'], executable='app',
                        args=man['benchmarks'][e['benchmark']][size], cwd=cwd, env=build_env,
                        flags=flags, verify=output_ok, smoke=ctx.smoke,
                    )
                    env['XDG_CACHE_HOME'] = workflow[-1]['env']['XDG_CACHE_HOME']
                    training[e['id']] = {
                        'size': size, 'steps': workflow,
                        'run': {'argv': [exe, *man['benchmarks'][e['benchmark']][size]],
                                'env': {**M.SINGLE_THREAD_ENV, **env}, 'cwd': cwd},
                    }
                else:
                    exe = v['bin']
                    cmd = [bender, '--aot', v['srcs'], *flags, '-o', exe]
                    if os.getenv('BENCH_OPTIMIZED_BACKEND'):
                        cmd = bender_modes.optimized_command(bender, v['srcs'], exe,
                                                             man['benchmarks'][e['benchmark']][size])
                    ctx.sh(cmd, cwd=cwd, env=build_env)
                native_argv[e['id']] = [exe]
            except (OSError, BuildError, UnicodeError, pgo.TrainingError) as exc:
                err = f'build failed: {exc}'
        else:
            for c in e['build']:
                r = subprocess.run(['/bin/bash', '-c', x.sub(c, **v)], cwd=v['out'], capture_output=True, text=True)
                if r.returncode:
                    err = 'build failed: ' + (r.stderr or r.stdout)[-300:].replace('\n', ' ')
                    break
        e_status = err or 'built'
        if err:
            log(f'  {err}')
        status[e['id']] = e_status

    # Native images have independent WPO graphs, compiler processes and output
    # trees. Leave other toolchains' shared setup and training in serial order.
    if jobs > 1:
        list(ordered(jobs, build_entry, [e for e in ents if e['lang'] == bender_modes.COLD_NATIVE]))
    for e in ents:
        if jobs == 1 or e['lang'] != bender_modes.COLD_NATIVE:
            build_entry(e)
        if status.get(e['id']) == 'built':
            live.append(e)

    def run_entry(e, size, spin):
        v = x.ev(e)
        b = man['benchmarks'][e['benchmark']]
        if e['id'] in native_argv:
            cmd = native_argv[e['id']] + b[size]
        else:
            cmd = shlex.split(x.sub(e['run'], args=' '.join(shlex.quote(a) for a in b[size]), **v))
        cwd = x.sub(e['cwd'], **v)
        os.makedirs(cwd, exist_ok=True)
        env = run_env(e, v)
        if e['id'] in training:
            env = training[e['id']]['run']['env']
        timeout = ctx.peer_timeout if e['lang'] in peer_tools else 1800
        r = M.run_once(cmd, env, spin, cwd=cwd, timeout=timeout)
        ok = r['rc'] == 0 and verify(man, e, size, r['stdout'])
        sample = {'ms': r['wall_s'] * 1000.0, 'rss_mb': (r['rss_bytes'] or 0) / 2**20,
                  'ok': ok, 'rc': r['rc'], 'stderr_tail': r['stderr_tail']}
        if e['lang'] in peer_tools:
            sample['stdout_sha256'] = hashlib.sha256(r['stdout'].encode('utf-8')).hexdigest()
        return sample

    results = {e['id']: {'status': status[e['id']], 'warmup_ok': None, 'samples': []} for e in live}
    # untimed check-size run: first exec of a fresh binary on macOS is slow (signature scan); also verifies
    for e in list(live):
        s = run_entry(e, 'check', None)
        results[e['id']]['warmup_ok'] = s['ok']
        if e['lang'] in peer_tools:
            results[e['id']]['check_run'] = s
        if not s['ok']:
            status[e['id']] = 'check-size output mismatch or failure: ' + (s['stderr_tail'] or f'rc={s["rc"]}')[-200:]
            log(f'[ext] {e["id"]}: CHECK FAILED')
        else:
            status[e['id']] = 'verified'
    pgo_entries = [e for e in ents if e['lang'] == bender_modes.PGO]
    benches = [b for b in man['benchmarks'] if any(e['benchmark'] == b for e in live + pgo_entries)]
    if ctx.smoke:
        for e in live:
            results[e['id']]['samples'].append(run_entry(e, 'check', None) if results[e['id']]['warmup_ok'] else
                                               {'ms': 0, 'rss_mb': 0, 'ok': False, 'rc': -1, 'stderr_tail': ''})
    else:
        for blk in range(ctx.blocks):
            def measure_case(item):
                bi, b = item
                es = [e for e in live if e['benchmark'] == b and results[e['id']]['warmup_ok']
                      and (e['lang'] not in peer_tools or all(s['ok'] for s in results[e['id']]['samples']))]
                if es:
                    k = (blk + bi) % len(es)
                    es = es[k:] + es[:k]
                    if blk % 2:
                        es = es[::-1]
                for e in es:
                    s = run_entry(e, size, spin_bin)
                    results[e['id']]['samples'].append(s)
                    verdict = 'ok' if s['ok'] else f'rejected (rc={s["rc"]})'
                    log(f'[ext] block {blk} {e["id"]}: {s["ms"]:.0f} ms {s["rss_mb"]:.1f} MiB {verdict}')
            list(ordered(jobs, measure_case, enumerate(benches)))
    cols = []
    for p in ctx.langs:
        for k in LANG_KEYS.get(p, []):
            if (k == bender_modes.PGO or any(e['lang'] == k for e in live)) and label(k) not in cols:
                cols.append(label(k))
    med = {'ms': {}, 'rss': {}}
    lab_of = {e['id']: label(e['lang']) for e in live}
    for e in live:
        ok = [s for s in results[e['id']]['samples'] if s['ok']]
        if e['lang'] == bender_modes.PGO and len(ok) != len(results[e['id']]['samples']):
            continue
        if e['lang'] in peer_tools and len(ok) != ctx.blocks:
            continue
        if ok:
            med['ms'][(e['benchmark'], lab_of[e['id']])] = statistics.median(s['ms'] for s in ok)
            med['rss'][(e['benchmark'], lab_of[e['id']])] = statistics.median(s['rss_mb'] for s in ok)
    md = ['# Extended multi-language suite', '',
          'Single thread; wall time of the whole process (includes runtime start-up and, for Julia, JIT compilation); '
          'median over blocks; peak RSS from wait4 ru_maxrss. `-` = not run (no implementation, skipped toolchain, '
          'build failure or wrong output). Lua = the installed Lua (see versions below). Fortran runs only on request.', '']
    md += tables(med, benches, cols, ctx.smoke, ctx.analyze)
    md += ['### Extended suite: status', '']
    for k in keys:
        if status.get(label(k)) != 'ok':
            md.append(f'- {label(k)}: {status.get(label(k))}')
    bad = [(i, s) for i, s in status.items() if '/' in i and s not in ('verified',)]
    md += [f'- {i}: {s}' for i, s in bad]
    wrong = [i for i, r in results.items() if r['samples'] and any(not s['ok'] for s in r['samples'])]
    peer_ids = {e['id'] for e in ents if e['lang'] in peer_tools}
    md += [f'- {i}: timed result rejected ({"row withheld" if i in training or i in peer_ids else "sample excluded"})'
           for i in wrong]
    if skipped_mt:
        md.append('- not run (multi-threaded upstream, use --include-mt): ' + ', '.join(skipped_mt))
    md.append('')
    if versions:
        md += ['### Extended suite: toolchains', ''] + [f'- {l}: {v}' for l, v in versions.items() if v] + ['']
    md += [f'- note: {n}' for n in notes]
    have = {(e['benchmark'], label(e['lang'])) for e in man['entries']}
    gaps = [(b, c) for b in man['benchmarks'] for c in cols if (b, c) not in have]
    if gaps:
        md += ['### Extended suite: coverage gaps (no implementation yet)', '']
        for c in cols:
            g = [b for b, cc in gaps if cc == c]
            if g:
                md.append(f'- {c}: ' + ', '.join(g))
        md.append('')
    failed_pgo = [
        i for i in (e['id'] for e in pgo_entries)
        if (i not in results or not results[i]['warmup_ok'] or not results[i]['samples']
            or any(not s['ok'] for s in results[i]['samples']))
    ]
    if bender_modes.PGO in wanted and not pgo_entries:
        failed_pgo.append(bender_modes.PGO)
    res = {'bender_commands': {k: v for k, v in bender_cmds.items() if k in cols}, 'size': size, 'columns': cols, 'status': status, 'results': results, 'gaps': gaps, 'versions': versions,
           'pgo_training': training, 'failed_pgo': failed_pgo, 'peer_builds': peer_builds,
           'median_ms': {f'{b}/{c}': v for (b, c), v in med['ms'].items()},
           'median_rss_mib': {f'{b}/{c}': v for (b, c), v in med['rss'].items()}}
    return res, '\n'.join(md) + '\n'
