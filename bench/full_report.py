"""AI-authored reducer for the serial benchmark runner. No subprocesses."""
import csv
import math
from pathlib import Path
from statistics import median

from full_catalog import ARM_LABELS, extended_id, panel_name, game_name, ruby_native


def finish(cell, samples, blocks, reason):
    if len(samples) == blocks and all(isinstance(ms, (int, float)) and math.isfinite(ms) and ms > 0 for ms in samples):
        cell.update(status='accepted', median_ms=median(samples), samples_ms=samples)
    else:
        cell.update(status=reason, median_ms=None, samples_ms=[])


def reduce_cell(entry, packet, game, stalin, blocks):
    suite, case, arm = (entry[k] for k in ('suite', 'workload', 'arm'))
    cell = {**entry, 'status': 'no port', 'median_ms': None, 'samples_ms': []}
    if not entry['port']:
        return cell
    name = panel_name(arm)
    panel = packet.get('suites', {})
    if suite == 'eight-row':
        micro = panel.get(suite, {})
        rows = micro.get('samples', {}).get(name, [])
        values = [row['rows'][case] for row in rows if row['rc'] == 0 and case in row['rows']]
        failure = micro.get('peer_failures', {}).get(name, {}).get(case)
        reason = (f"rejected ({failure['rc']})" if failure else
                  packet.get('status', {}).get(name, 'not run'))
        finish(cell, values, blocks, reason if not rows else (reason if failure else 'incomplete row'))
    elif suite == 'extended':
        extended = panel.get(suite, {})
        name = arm if arm == 'haxe-jit' else name
        key = extended_id(case, arm)
        row = extended.get('results', {}).get(key, {})
        samples = [sample['ms'] for sample in row.get('samples', []) if sample['ok'] and sample['rc'] == 0]
        status = extended.get('status', {})
        if not row.get('warmup_ok'):
            samples = []
        reason = status.get(key, status.get(name, 'not run'))
        finish(cell, samples, blocks, reason if reason != 'verified' else 'timed result rejected or incomplete')
    elif suite == 'ruby-native':
        native = panel.get(suite)
        arm_receipt = native.get('arms', {}).get(name, {}) if native else {}
        samples = ruby_native.verified_samples(native)[case].get(name, []) if native else []
        reason = arm_receipt.get('failures', {}).get(case, arm_receipt.get('status', 'not run'))
        finish(cell, samples, blocks, reason if reason != 'verified' else 'incomplete row')
    elif suite == 'game':
        record = game.get(case, {})
        name = game_name(arm)
        runs = [row for row in record.get('runs', []) if row['arm'] == name and row['pair'] >= 0 and row['attempt'] == 0
                and row['status'] == 0 and row['stdout_sha256'] == record['oracle_sha256']]
        reason = record.get('skips', {}).get(name, 'incomplete row' if record else 'not run')
        timed = [attempt for attempt in record.get('pair_attempts', []) if attempt['pair'] >= 0 and attempt['attempt'] == 0]
        cell['load_flagged_blocks'] = sum(item['flagged'] for item in timed)
        finish(cell, [row['elapsed_ns'] / 1_000_000 for row in runs], blocks, reason)
    elif suite == 'stalin':
        record = stalin.get('results', {}).get(case, {}).get(arm, {})
        reason = record.get('status', 'not run')
        samples = [row['ms'] for row in record['samples'] if row['rc'] == 0] if reason == 'verified' else []
        finish(cell, samples, blocks, reason if reason != 'verified' else 'incomplete row')
    return cell


def write(out, entries, arms, packet, game, stalin, blocks, stage_failures, *, wpo=None, jobs=1, optimized=None):
    ranked = [reduce_cell(entry, packet, game, stalin, blocks) for entry in entries]
    with (out / 'results.csv').open('w', newline='') as file:
        fields = ('suite', 'workload', 'arm', 'port', 'status', 'median_ms', 'samples_ms', 'load_flagged_blocks', 'jobs')
        csvout = csv.DictWriter(file, fields)
        csvout.writeheader()
        for cell in ranked:
            csvout.writerow({**cell, 'jobs': jobs, 'samples_ms': ';'.join(str(ms) for ms in cell['samples_ms'])})

    lines = ['# Benchmark comparison', '', 'AI-authored report. One column per execution mode; '
             'milliseconds, lower is faster.', '',
             'Warm micros report in-process times. Other suites report whole processes, including startup. '
             'Offline compilation is excluded. `—` means there was no accepted timing.', '',
             'Game keeps original attempts; its load flags are in [results.csv](results.csv). '
             'Only complete timing series are shown.', '']
    if jobs > 1:
        lines += [f'**Concurrent screen: up to {jobs} workers.** Shared CPU and memory can affect '
                  'timings. Confirm changes with `--jobs 1` before publication.', '']
    if wpo is not None:
        mode = 'experimental WPO requested' if wpo else 'default native passes'
        if optimized:
            mode = f'production {optimized}, shared WPO training requested, experimental numeric passes, no JIT'
            lines += ['Static ranking is retained for rejected stdin profiles or zero native kernels. '
                      'Check each `.optimization/build.json` for profile acceptance.', '']
        lines += [f'Bender native: {mode}. {blocks} blocks. See [configuration](configuration.json).', '']
    lines += [f'- {name}: {value}' for name, value in stage_failures.items()]
    if stage_failures:
        lines.append('')
    descriptions = {
        'eight-row': 'Warm microbenchmarks', 'extended': 'Extended workloads', 'game': 'Benchmarks Game',
        'stalin': 'Stalin old and FDLCC workloads',
    }
    # Keep receipt keys stable for comparisons; share the whole-process table.
    def section(cell):
        return 'extended' if cell['suite'] == 'ruby-native' else cell['suite']

    for suite in dict.fromkeys(section(cell) for cell in ranked):
        rows = {}
        for cell in ranked:
            if section(cell) == suite:
                rows.setdefault(cell['workload'], {})[cell['arm']] = cell
        lines.extend([f'## {descriptions[suite]}', '',
                      '| Workload | ' + ' | '.join(ARM_LABELS[arm] for arm in arms) + ' |',
                      '|---|' + '---:|' * len(arms)])
        for name, cells in rows.items():
            times = [f'{cells[arm]["median_ms"]:.4g}' if cells[arm]['median_ms'] is not None else '—'
                     for arm in arms]
            lines.append(f'| {name} | ' + ' | '.join(times) + ' |')
        lines.append('')
    accepted = sum(cell['status'] == 'accepted' for cell in ranked)
    lines += ['## Coverage', '', f'{accepted}/{len(ranked)} case/mode combinations have accepted timings. '
              'See [coverage.csv](coverage.csv) for port availability and [results.csv](results.csv) for '
              'individual failures and sample times.', '']
    (Path(out) / 'README.md').write_text('\n'.join(lines), encoding='utf-8')
    return accepted
