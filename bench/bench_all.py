#!/usr/bin/env python3
"""AI-authored serial driver for the complete cross-language benchmark catalog."""
import argparse
from collections import Counter
import csv
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import mkdtemp, TemporaryDirectory

import full_catalog as catalog
import full_report
from full_catalog import ROOT, SUITES, ARM_LABELS
from measure import SINGLE_THREAD_ENV

DAILY = ('bender-aot-native', 'c', 'rust', 'julia', 'go', 'sbcl', 'zig', 'luajit')
PASSES = ('TVEC_BOUNDS', 'NEST', 'DIRECT', 'STATE', 'UNBOXED', 'RECURSIVE', 'SCALAR')


def compiler_env(wpo):
    # Keep profile, incremental and diagnostic settings out of both arms.
    env = {k: v for k, v in os.environ.items() if not k.startswith('BENDER_WPO_')}
    env['BENCH_NATIVE_WPO'] = '1' if wpo else '0'
    if wpo:
        env.update({'BENDER_WPO_' + key: '1' for key in PASSES})
    return env


def verify_wpo(out):
    """Refuse to time a compiler that silently ignores the experimental settings."""
    with TemporaryDirectory(dir=out) as tmp:
        for enabled in (False, True):
            target = Path(tmp) / ('on' if enabled else 'off')
            command = [ROOT / 'build/bender', '--aot', 'test/suite-wpo-bounds.ben',
                       '--native', '--no-auto-pgo', '--no-jit', '-c', '-o', target]
            failures = {}
            if not invoke('wpo-check', command, out / f'wpo-{target.name}.log', failures,
                          compiler_env(enabled)):
                raise ValueError(failures['wpo-check'])
            count = (target.parent / (target.name + '-native/native.c')).read_text().count('tvec bounds')
            if bool(count) != enabled:
                raise ValueError(f'WPO bounds check failed: {target.name} emitted {count} guards')
            print(f'WPO bounds fixture ({target.name}): {count} guards', flush=True)


def selection(text, allowed):
    items = text.split(',')
    if len(set(items)) != len(items) or any(item not in allowed for item in items):
        raise argparse.ArgumentTypeError(f'expected unique choices from {", ".join(allowed)}')
    return items


def print_catalog(entries, arms, suites):
    print('Comparison modes:')
    for arm in arms:
        print(f'  {arm}: {ARM_LABELS[arm]}')
    print(f'\nWorkloads: {sum(len(SUITES[suite]) for suite in suites)}')
    for suite in suites:
        print(f'\n{suite} ({len(SUITES[suite])})')
        for workload in SUITES[suite]:
            available = [e['arm'] for e in entries
                         if e['suite'] == suite and e['workload'] == workload and e['port']]
            print(f'  {workload}: {", ".join(available) or "no ports"}')
    totals = Counter(entry['arm'] for entry in entries if entry['port'])
    print('\nPorts per mode:', ', '.join(f'{arm}={totals[arm]}' for arm in arms))
    missing = sum(not entry['port'] for entry in entries)
    print(f'Missing ports: {missing}/{len(entries)} case/mode combinations')
    print('Inventory only: no builds, toolchain probes or benchmark workloads were run.')


def recorded(path):
    return json.loads(path.read_text()) if path.is_file() else {}


def invoke(label, argv, log, failures, env):
    print(f'[{label}] {log}', flush=True)
    try:
        with log.open('w') as stream:
            result = subprocess.run(argv, cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=stream,
                                    stderr=subprocess.STDOUT, check=False)
        if result.returncode == 0:
            return True
        failures[label] = f'exit {result.returncode}; see `{log}`'
    except OSError as exc:
        failures[label] = str(exc)
    return False


def write_coverage(out, entries):
    with (out / 'coverage.csv').open('w', newline='') as file:
        writer = csv.DictWriter(file, ('suite', 'workload', 'arm', 'port'))
        writer.writeheader()
        writer.writerows(entries)


def run(opts, out, entries):
    env = compiler_env(opts.wpo)
    config = dict(arms=opts.arms, suites=opts.suites, blocks=opts.blocks, timeout=opts.timeout,
                  wpo=opts.wpo, requested_passes=[k for k in env if k.startswith('BENDER_WPO_')])
    (out / 'configuration.json').write_text(json.dumps(config, indent=2) + '\n')
    print(json.dumps(config), flush=True)
    write_coverage(out, entries)
    failures, packet, game, stalin = {}, {}, {}, {}
    active = {(entry['suite'], entry['arm']) for entry in entries if entry['port']}
    if not opts.no_build_bender and any(arm.startswith('bender-') for _, arm in active):
        invoke('bender-build', ['make', '-j2'], out / 'bender-build.log', failures, env)
    if opts.wpo:
        if failures:
            raise ValueError(failures['bender-build'])
        verify_wpo(out)

    panels = [s for s in ('eight-row', 'extended', 'ruby-native') if s in opts.suites]
    panel_arms = list(dict.fromkeys(catalog.panel_name(arm) for arm in opts.arms
                                  if any((suite, arm) in active for suite in panels)))
    if panel_arms:
        panel_dir = out / 'panel'
        panel_dir.mkdir()
        invoke('panel', [ROOT / 'bench/micro/bench-all', '--suites', ','.join(panels),
                         '--langs', ','.join(panel_arms), '--out', panel_dir,
                         '--blocks', str(opts.blocks), '--peer-timeout', str(opts.timeout),
                         *([] if opts.deep else ['--skip-matrix']),
                         '--no-build-bender'], panel_dir / 'run.log', failures, env)
        packet = recorded(panel_dir / 'results.json')

    game_arms = list(dict.fromkeys(catalog.game_name(arm) for arm in opts.arms if ('game', arm) in active))
    if game_arms:
        game_dir = out / 'game'
        game_dir.mkdir()
        reference = catalog.load_module('full_game_fasta', 'bench/benchmarksgame/game_fasta_reference.py')
        try:
            reference.write_verified_stdin(game_dir / 'input.400000.fa')
        except (OSError, ValueError) as exc:
            failures['game-input'] = str(exc)
        else:
            runner = [sys.executable, '-B', ROOT / 'bench/benchmarksgame/compare-languages.py']
            args = [game_dir, '--arms', ','.join(game_arms), '--keep-going']
            if invoke('game-build', [*runner, 'build', *args], game_dir / 'build.log', failures, env):
                invoke('game', [*runner, 'measure', *args, '--pairs', str(opts.blocks),
                                '--per-language-timeout', str(opts.timeout), '--skip-quiet-check'],
                       game_dir / 'run.log', failures, env)
        game = recorded(game_dir / 'results.json')

    if 'stalin' in opts.suites:
        try:
            stalin = catalog.stalin.run(opts.stalin_source, out / 'stalin', opts.arms, opts.blocks,
                                        opts.timeout, {**env, **SINGLE_THREAD_ENV})
        except (OSError, ValueError) as exc:
            failures['stalin'] = str(exc)
            stalin = recorded(out / 'stalin/results.json')

    accepted = full_report.write(out, entries, opts.arms, packet, game, stalin, opts.blocks, failures,
                                 wpo=opts.wpo)
    print(f'{accepted}/{len(entries)} accepted timings: {out / "README.md"}', flush=True)
    return int(bool(failures) or (opts.require_complete and accepted != len(entries)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--list', action='store_true', help='show selected inventory without executing anything')
    parser.add_argument('--deep', action='store_true', help='all suites and modes, five blocks and matrix companion')
    parser.add_argument('--wpo', action='store_true', help='request seven experimental native passes without PGO')
    parser.add_argument('--out', type=Path, help='new report directory (default: unique directory under build/)')
    parser.add_argument('--arms', type=lambda text: selection(text, ARM_LABELS))
    parser.add_argument('--suites', type=lambda text: selection(text, SUITES))
    parser.add_argument('--blocks', type=int)
    parser.add_argument('--timeout', type=int, default=600, help='seconds per Game, Stalin or native-peer trial')
    parser.add_argument('--no-build-bender', action='store_true')
    parser.add_argument('--stalin-source', type=Path,
                        default=Path(os.environ.get('STALIN_SOURCE', Path.home() / 'Development/Projects/stalin')),
                        help='Stalin checkout or benchmarks directory')
    parser.add_argument('--require-complete', action='store_true',
                        help='fail if any requested case/mode has no accepted samples')
    opts = parser.parse_args()
    opts.arms = opts.arms or list(ARM_LABELS if opts.deep else DAILY)
    opts.suites = opts.suites or (list(SUITES) if opts.deep else ['eight-row'])
    if opts.blocks is None:
        opts.blocks = 5 if opts.deep else 3
    if opts.wpo and 'bender-aot-native' not in opts.arms:
        parser.error('--wpo requires bender-aot-native')
    if opts.blocks < 1 or opts.timeout < 1:
        parser.error('blocks and timeout must be positive')
    entries = catalog.inventory(opts.arms, opts.suites)
    try:
        if opts.list:
            if opts.out is not None:
                out = opts.out.resolve()
                out.mkdir(parents=True, exist_ok=False)
                write_coverage(out, entries)
            print_catalog(entries, opts.arms, opts.suites)
            return int(opts.require_complete and any(not entry['port'] for entry in entries))
        if opts.out is None:
            (ROOT / 'build').mkdir(exist_ok=True)
            out = Path(mkdtemp(prefix='bench-all-', dir=ROOT / 'build'))
        else:
            out = opts.out.resolve()
            out.mkdir(parents=True, exist_ok=False)
        return run(opts, out, entries)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'bench: {exc}\n')


if __name__ == '__main__':
    sys.exit(main())
