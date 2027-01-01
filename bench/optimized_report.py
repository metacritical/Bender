"""Join Bender-only runs with a frozen language catalog. AI-authored by OpenAI GPT-6.3 Astra."""
import argparse
import csv
import json
import math
from pathlib import Path
from statistics import geometric_mean, median

NATIVE = 'bender-aot-native'


def cells(folder, blocks, backend=None):
    config = json.loads((folder / 'configuration.json').read_text())
    if config['blocks'] != blocks or config['jobs'] != 1:
        raise ValueError(f'{folder}: different block count or concurrent run')
    if backend and (config['arms'] != [NATIVE] or config.get('backend') != backend
                    or not config.get('shared_pgo') or config.get('profile') != 'production'
                    or not config.get('wpo') or config.get('jit') is not False):
        raise ValueError(f'{folder}: unexpected optimization policy')
    seen = set()
    with (folder / 'results.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            key = row['suite'], row['workload'], row['arm']
            if key in seen or row['arm'] not in config['arms']:
                raise ValueError(f'{folder}: unexpected or duplicate {key}')
            seen.add(key)
            if row['status'] == 'accepted':
                values = [float(s) for s in row['samples_ms'].split(';')]
                if (len(values) != blocks or not all(math.isfinite(x) and x > 0 for x in values)
                        or not math.isclose(median(values), float(row['median_ms']), rel_tol=1e-6)):
                    raise ValueError(f'{folder}: invalid timing {key}')
            if backend:
                row['arm'] = 'optimized-' + backend
            yield row


def fill_missing(original, retry):
    """Preserve the first complete series regardless of the repeat's speed."""
    replacements = {(r['suite'], r['workload']): r for r in retry}
    for i, old in enumerate(original):
        new = replacements.pop((old['suite'], old['workload']), None)
        if not new:
            continue
        if new['port'] != old['port'] or new['arm'] != old['arm']:
            raise ValueError('retry mode or port mismatch')
        if old['status'] != 'accepted' and new['status'] == 'accepted':
            original[i] = new
    if replacements:
        raise ValueError('unexpected retry workload')


def compare(previous, runs, out, retry=None):
    config = json.loads((previous/'configuration.json').read_text())
    if config.get('wpo') or NATIVE not in config['arms']:
        raise ValueError('expected an unoptimized native reference catalog')
    rows = list(cells(previous, config['blocks']))
    def coverage(items, arm):
        return {(r['suite'], r['workload'], r['port']) for r in items if r['arm'] == arm}
    for backend, folder in runs.items():
        extra = list(cells(folder, config['blocks'], backend))
        if retry:
            fill_missing(extra, cells(retry/backend, config['blocks'], backend))
        if coverage(rows, NATIVE) != coverage(extra, 'optimized-' + backend):
            raise ValueError('mismatched workload inventory')
        rows.extend(extra)
    out.mkdir(parents=True, exist_ok=False)
    sources = dict(baseline=str(previous), candidates={k:str(v) for k,v in runs.items()},
                   retry=str(retry) if retry else None, policy="first complete series")
    (out/'sources.json').write_text(json.dumps(sources, indent=2)+'\n')
    with (out/'results.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    valid = {(r['suite'], r['workload'], r['arm']): float(r['median_ms'])
             for r in rows if r['status'] == 'accepted'}
    lines = ['# Bender production WPO reruns', '',
             'AI-run. Medians in milliseconds, lower is faster. Original peer and native samples '
             'are from a different session. Training uses benchmark inputs and is excluded. '
             'The warm suite times in-process work; other suites include startup. '
             'See [samples, load warnings and missing results](results.csv).', '',
             'Ratios are geometric means of optimized / baseline times over accepted shared rows. '
             'Wins count lower medians. Small differences can be noise.', '',
             '| Suite | Backend | Matched | Wins | Ratio |', '|---|---|---:|---:|---:|']
    inventory = [(r['suite'], r['workload']) for r in rows if r['arm'] == NATIVE and r['port'] == 'True']
    modes = [NATIVE, *('optimized-' + k for k in runs)]
    for suite in dict.fromkeys(s for s, _ in inventory):
        for mode in modes[1:]:
            ratios = [valid[s,w,mode]/valid[s,w,NATIVE] for s,w in inventory if s == suite
                      and (s,w,mode) in valid and (s,w,NATIVE) in valid]
            if ratios:
                lines.append(f'| {suite} | {mode} | {len(ratios)} | {sum(q < 1 for q in ratios)} | {geometric_mean(ratios):.3f} |')
    lines += ['', '| Suite | Workload | ' + ' | '.join(modes) + ' |',
              '|---|---|' + '---:|' * len(modes)]
    for s,w in inventory:
        values = [f'{valid[s,w,m]:.6g}' if (s,w,m) in valid else '—' for m in modes]
        lines.append(f'| {s} | {w} | ' + ' | '.join(values) + ' |')
    (out/'README.md').write_text('\n'.join(lines)+'\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('previous', type=Path)
    parser.add_argument('--c', type=Path, required=True)
    parser.add_argument('--direct', type=Path)
    parser.add_argument('--retry', type=Path, help='root of per-backend retries; fill missing rows only')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    compare(args.previous, {k: v for k,v in [('c', args.c), ('direct', args.direct)] if v}, args.out, args.retry)
