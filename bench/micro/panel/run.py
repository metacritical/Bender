#!/usr/bin/env python3
"""AI-authored multi-language micro-benchmark panel runner (entry: bench/micro/bench-all).

Builds every available language from bench/micro/upstream/<lang> (+ panel/patches), runs the
panel in rotating blocks, and prints/writes median tables, ratios, geomeans, peak RSS and flags.
Default suites: `eight-row`, `extended`, and `ruby-native` (see README).
"""
import argparse, datetime, importlib.util, json, os, platform, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import analyze, apple_matrix, bender_modes, langs, measure, peer_micros, ruby_native  # noqa: E402
from bench_workers import ordered
from clean_builds import OutputBusy, lock_output  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, '../../..'))


def log(msg):
    print(msg, file=sys.stderr, flush=True)


def prepare(ctx, wanted, results):
    """Build each wanted language once. Returns {lang: (argv, env)} for buildable ones."""
    ready = {}
    os.makedirs(ctx.build, exist_ok=True)
    spin_bin = ctx.spin_bin
    import shutil
    if shutil.which('cc'):
        subprocess.run(['cc', '-O2', '-o', spin_bin, os.path.join(HERE, 'spin.c')], check=True)
    for l in wanted:
        log(f'[build] {l}')
        t0 = time.time()
        try:
            if l in ruby_native.PEERS:
                cmd, env, version, build = peer_micros.prepare(ctx, l)
                if build is not None:
                    results['peer_micro_builds'][l] = build
            else:
                cmd, env = langs.BUILDERS[l](ctx)
                version = langs.version(l, ctx.repo, cmd)
            ready[l] = (cmd, env)
            results['status'][l] = 'built'
            results['versions'][l] = version
            results['commands'][l] = cmd
            results['lang_env'][l] = env
            if l in bender_modes.VARIANTS:
                results['bender_modes'][l] = {'description': bender_modes.VARIANTS[l]['desc'], 'jit': bender_modes.VARIANTS[l]['jit'],
                                              'eight_row_build': ctx.build_cmds.get(l), 'eight_row_run': {'argv': cmd, 'env': env}}
        except langs.Skip as e:
            results['status'][l] = f'skipped: {e}'
            log(f'  skipped: {e}')
        except langs.BuildError as e:
            results['status'][l] = f'build failed: {e}'
            log(f'  BUILD FAILED: {e}')
        log(f'  ({time.time() - t0:.1f}s)')
    return ready


def run_eight_row(ctx, ready, blocks, smoke):
    order = list(ready)
    samples = {l: [] for l in order}
    failures = {l: {} for l in order if l in ruby_native.PEERS}
    spin_bin = None if smoke else ctx.spin_bin
    for b in range(blocks):
        k = b % len(order) if order else 0
        seq = order[k:] + order[:k]
        if b % 2 == 1:
            seq = list(reversed(seq))
        def measure_language(l):
            cmd, env = ready[l]
            if l in failures:
                r = peer_micros.run(ctx, l, cmd, env, spin_bin, failures[l])
                samples[l].append(dict(r, block=b))
                log(f'[run] block {b} {l}: rows={len(r["rows"])}')
                return
            r = measure.run_once(cmd, env, spin_bin)
            rows = measure.parse_rows(r['stdout'])
            ok = r['rc'] == 0 and all(x in rows for x in analyze.ROWS)
            samples[l].append({'block': b, 'rc': r['rc'], 'rows': rows, 'rss_bytes': r['rss_bytes'],
                               'wall_s': r['wall_s'], 'stderr_tail': r['stderr_tail']})
            log(f'[run] block {b} {l}: rc={r["rc"]} rows={len(rows)}{"" if ok else "  <-- FAILED"}')
        # Each language owns its own sample list. Finish a block before rotating.
        list(ordered(getattr(ctx, 'jobs', 1), measure_language, seq))
    for name, rows in failures.items():
        for sample in samples[name]:
            for row in rows:
                sample['rows'].pop(row, None)
    md, an = analyze.analyze(samples, order)
    if any(failures.values()):
        md += '\n### Native peer micro failures\n\n' + '\n'.join(
            f'- {name}/{row}: result rejected (rc={failure["rc"]}); see results.json'
            for name, rows in failures.items() for row, failure in rows.items()) + '\n'
    return {'order': order, 'samples': samples, 'analysis': an, 'peer_failures': failures}, md


def load_extended():
    path = os.path.join(REPO, 'bench/micro/extended/suite.py')
    if not os.path.exists(path):
        return None
    spec = importlib.util.spec_from_file_location('extended_suite', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def host_info():
    return {'platform': platform.platform(), 'machine': platform.machine(), 'cpu_count': os.cpu_count(),
            'python': sys.version.split()[0], 'date': datetime.datetime.now().isoformat(timespec='seconds')}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--out', default=os.path.join(os.environ.get('TMPDIR', tempfile.gettempdir()), 'bender-micro-panel'),
                    help='scratch/build/results directory (default $TMPDIR/bender-micro-panel)')
    ap.add_argument('--blocks', type=int, default=5)
    ap.add_argument('--jobs', type=int, choices=range(1, 33), default=1)
    ap.add_argument('--skip-matrix', action='store_true', help='omit the separate Apple matrix companion')
    ap.add_argument('--langs', help='comma list; group alias bender-all = all Bender variants')
    ap.add_argument('--all-langs', action='store_true', help='also run Fortran, Bun and Deno')
    ap.add_argument('--suites', default='eight-row,extended,ruby-native',
                    help='comma list: eight-row, extended, ruby-native (default: all three)')
    ap.add_argument('--include-mt', action='store_true',
                    help='extended suite: also run entries whose upstream is multi-threaded and cannot be pinned')
    ap.add_argument('--build-hl', action='store_true',
                    help='extended suite: build HashLink\'s hl VM from source (enables the HL/JIT haxe-jit arm)')
    ap.add_argument('--smoke', action='store_true', help='one run per language, no warm-start spin')
    ap.add_argument('--no-build-bender', action='store_true', help='do not run `make` for the repo Bender')
    ap.add_argument('--peer-timeout', type=int, default=600,
                    help='maximum seconds per native peer process in eight-row and extended')
    ap.add_argument("--ane-bender", help="explicitly run private ANE via this ANE-enabled Bender CLI")
    ap.add_argument("--matrix-threads", type=int, default=1,
                    help="CPU workers for the matched Float32 matrix companion only")
    ap.add_argument("--matrix-julia-threads", type=int,
                    help="override the Julia BLAS worker count in the matrix companion")
    a = ap.parse_args()
    if a.blocks < 1:
        ap.error("blocks must be positive")
    if a.peer_timeout < 1:
        ap.error("peer timeout must be positive")
    if a.matrix_threads < 1 or (a.matrix_julia_threads is not None and a.matrix_julia_threads < 1):
        ap.error("matrix worker counts must be positive")
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    default_langs = langs.ALL_LANGS if a.all_langs else langs.DEFAULT_LANGS
    wanted = bender_modes.expand(a.langs.split(',') if a.langs else [*default_langs, *ruby_native.PEERS])
    for l in wanted:
        if l not in langs.BUILDERS and l not in ruby_native.PEERS:
            sys.exit(f'unknown language {l}; known: {",".join([*langs.ALL_LANGS, *ruby_native.PEERS])} (group: bender-all)')
    try:
        with lock_output(out):
            return run_panel(a, out, wanted)
    except OutputBusy as exc:
        ap.exit(1, f'{exc}\n')


def run_panel(a, out, wanted):
    blocks = 1 if a.smoke else a.blocks
    ctx = langs.Ctx(REPO, out, log)
    ctx.jobs = getattr(a, 'jobs', 1)
    ctx.build_bender = not a.no_build_bender
    ctx.include_mt, ctx.build_hl = a.include_mt, a.build_hl
    ctx.peer_timeout = getattr(a, 'peer_timeout', 600)
    ctx.blocks, ctx.smoke, ctx.langs, ctx.measure, ctx.analyze = blocks, a.smoke, wanted, measure, analyze
    results = {'host': host_info(), 'env': measure.SINGLE_THREAD_ENV, 'blocks': blocks, 'smoke': a.smoke,
               'status': {}, 'versions': {}, 'commands': {}, 'lang_env': {}, 'suites': {},
               'bender_modes': {}, 'peer_micro_builds': {}}
    suites = a.suites.split(',')
    if 'eight-row' in suites:
        ready = prepare(ctx, [l for l in wanted if l not in langs.EXTENDED_ONLY], results)
    else:
        ready = {}   # extended-only run: the suite builds its own entries from manifest.json
    ctx.ready = ready
    results['jobs'] = ctx.jobs
    md_all = [f'Concurrent screen ({ctx.jobs} workers); timings include contention.'] if ctx.jobs > 1 else []
    for s in suites:
        if s == 'eight-row':
            res, md = run_eight_row(ctx, ready, blocks, a.smoke)
        elif s == 'extended':
            mod = load_extended()
            if mod is None:
                log('[suite] extended: bench/micro/extended/suite.py not present yet; skipping')
                continue
            # Bench-size extended training is an explicit measurement request.
            ctx.langs = wanted if a.langs else [l for l in wanted if l != bender_modes.PGO]
            res, md = mod.run(ctx)
        elif s == ruby_native.SUITE:
            ctx.langs = wanted
            res, md = ruby_native.run(ctx)
        else:
            sys.exit(f'unknown suite {s}')
        results['suites'][s] = res
        for v, d in (res.get('bender_commands') or {}).items():
            results['bender_modes'].setdefault(v, {})['extended'] = d
        md_all.append(md)
    if not getattr(a, 'skip_matrix', False) and 'eight-row' in suites and any(l == 'julia' or l.startswith('bender') for l in wanted):
        matrix, md = apple_matrix.run(ctx, wanted, ready, a, results['suites']['eight-row'])
        results['suites']['apple-matrix'] = matrix
        md_all.append(md)
    notes = ['## Build status', ''] + [f'- {l}: {results["status"].get(l, "see suite status section")}' for l in wanted] + ['']
    notes += ['## Versions', ''] + [f'- {l}: {v}' for l, v in results['versions'].items()] + ['']
    table = '\n'.join(md_all) + '\n' + '\n'.join(notes)
    with open(os.path.join(out, 'table.md'), 'w') as f:
        f.write(table)
    with open(os.path.join(out, 'results.json'), 'w') as f:
        json.dump(results, f, indent=1, default=str)
    print(table)
    print(f'results: {out}/results.json  table: {out}/table.md')
    failed = [l for l in ready if any(s['rc'] != 0 for s in results['suites'].get('eight-row', {}).get('samples', {}).get(l, []))]
    if a.langs and 'eight-row' in suites and bender_modes.PGO in wanted and bender_modes.PGO not in ready:
        failed.append(bender_modes.PGO)
    ext = results['suites'].get('extended', {})
    failed += [i for i, r in ext.get('results', {}).items()
               if r.get('warmup_ok') is False and i.split('/')[-1] not in ruby_native.PEERS]
    failed += ext.get('failed_pgo', [])
    failed += [name for name, arm in results["suites"].get("apple-matrix", {}).get("arms", {}).items()
               if arm["status"].startswith("failed")]
    failed += [name for name, arm in results["suites"].get(ruby_native.SUITE, {}).get("arms", {}).items()
               if name in ruby_native.BENDER_MODES and arm["status"] != "verified"]
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
