"""AI-authored analysis of micro panel results: median tables, ratios, geomeans, honest flags."""
import json, math, statistics, sys

ROWS = ['recursion_fibonacci', 'parse_integers', 'userfunc_mandelbrot', 'recursion_quicksort',
        'iteration_pi_sum', 'matrix_statistics', 'matrix_multiply', 'print_to_file']
INVALID_BELOW_MS = 0.001  # a row this fast is constant-folded / optimised away, not measured


def fmt(x):
    if x is None:
        return 'n/a'
    return f'{x:.1f}' if x >= 100 else f'{x:.3f}' if x >= 1 else f'{x:.4f}'


def modes_table(title, get, rows, cols, unit='ms'):
    """Compact Bender-modes comparison. get(row, col) -> value or None. Rows x Bender variants, then ratios
    to bender-interp and to Julia (<1 faster). Returns markdown lines ([] if no Bender variant ran)."""
    bc = [c for c in cols if c.startswith('bender')]
    if not bc:
        return []

    def f(v):
        return '-' if v is None else (f'{v:.1f}' if v >= 100 else f'{v:.2f}')

    def table(name, cell):
        out = [f'### {name}', '', '| row | ' + ' | '.join(bc) + ' |', '|---|' + '---:|' * len(bc)]
        return out + [f'| {r} | ' + ' | '.join(cell(r, c) for c in bc) + ' |' for r in rows] + ['']

    def rat(base):
        def cell(r, c):
            a, b = get(r, c), get(r, base)
            return '-' if not a or not b else f'{a / b:.2f}'
        return cell

    def gm(base):
        out = []
        for c in bc:
            xs = [get(r, c) / get(r, base) for r in rows if get(r, c) and get(r, base)]
            out.append(f'{math.exp(sum(map(math.log, xs)) / len(xs)):.2f}' if xs else '-')
        return '| **geomean** | ' + ' | '.join(out) + ' |'

    lines = table(f'{title}: Bender modes ({unit}, median)', lambda r, c: f(get(r, c)))
    for base, label in (('bender-interp', 'bender-interp'), ('julia', 'Julia')):
        if base in cols:
            t = table(f'{title}: Bender modes, ratio to {label} (<1 faster)', rat(base))
            lines += t[:-1] + [gm(base), '']
    return lines


def analyze(samples, order, rows=ROWS, title='Julia micro-benchmark language panel'):
    """samples: {lang: [{'rc','rows','rss_bytes'}...]}. Returns (markdown, analysis dict)."""
    med, raw, flags, rss, failed = {}, {}, [], {}, {}
    for l in order:
        med[l], raw[l] = {}, {}
        for r in rows:
            v = [s['rows'][r] for s in samples.get(l, []) if s.get('rc') == 0 and r in s['rows']]
            raw[l][r] = v
            if not v:
                continue
            m = statistics.median(v)
            if m < INVALID_BELOW_MS:
                flags.append((l, r, m))      # flagged invalid: never ranked
            else:
                med[l][r] = m
        mem = [s['rss_bytes'] for s in samples.get(l, []) if s.get('rss_bytes')]
        rss[l] = statistics.median(mem) / 2**20 if mem else None
        if not any(raw[l].values()):
            failed[l] = [s.get('stderr_tail', '') for s in samples.get(l, []) if s.get('stderr_tail')][:1]
    langs = [l for l in order if med[l]]

    def tab(name, f):
        out = [f'### {name}', '', '| row | ' + ' | '.join(langs) + ' |', '|---|' + '---|' * len(langs)]
        out += [f'| {r} | ' + ' | '.join(f(l, r) for l in langs) + ' |' for r in rows]
        return out

    def ratio(l, r, base):
        if base not in med:
            return None
        a, b = med[l].get(r), med[base].get(r)
        return a / b if a and b else None

    def rcell(base):
        return lambda l, r: 'n/a' if ratio(l, r, base) is None else f'{ratio(l, r, base):.2f}'

    def cell(l, r):
        if any(f[0] == l and f[1] == r for f in flags):
            return 'INVALID'
        return fmt(med[l].get(r))

    n = max((len(samples.get(l, [])) for l in order), default=0)
    lines = [f'# {title}', '', f'Single thread; median over {n} process run(s); each row is the minimum of the '
             f'in-process repetitions the port reports. INVALID = flagged measurement, excluded from ratios.', '']
    lines += tab('Median ms', cell) + ['']
    lines += tab('Ratio to C (<1 faster than C)', rcell('c')) + ['']
    lines += tab('Ratio to Julia', rcell('julia')) + ['']
    lines += ['### Geometric mean of ratio over the valid rows each language ran', '',
              '| language | rows | geomean vs C | geomean vs Julia |', '|---|---|---|---|']
    gm = {}
    for l in langs:
        def g(base):
            xs = [ratio(l, r, base) for r in rows]
            xs = [x for x in xs if x]
            return math.exp(sum(map(math.log, xs)) / len(xs)) if xs else None
        gc, gj = g('c'), g('julia')
        gm[l] = (gc, gj)
        s = lambda x: 'n/a' if x is None else f'{x:.2f}'
        lines.append(f'| {l} | {len(med[l])} | {s(gc)} | {s(gj)} |')
    lines += [''] + modes_table('Eight-row suite', lambda r, c: med.get(c, {}).get(r), rows, langs)
    lines += ['', '### Peak resident set size (MiB, median over runs; whole process incl. runtime)', '',
              '| language | peak RSS MiB |', '|---|---|']
    lines += [f'| {l} | {"n/a" if rss[l] is None else f"{rss[l]:.1f}"} |' for l in langs]
    lines += ['', '### Spread: worst per-row max/min across runs', '', '| language | worst max/min | row |', '|---|---|---|']
    for l in langs:
        w = (1.0, '')
        for r in rows:
            v = raw[l][r]
            if len(v) > 1 and min(v) > 0 and max(v) / min(v) > w[0]:
                w = (max(v) / min(v), r)
        lines.append(f'| {l} | {w[0]:.2f} | {w[1]} |')
    if flags:
        lines += ['', f'### Flagged invalid measurements (median < {INVALID_BELOW_MS} ms: constant-folded or optimised away)', '']
        lines += [f'- {l} / {r}: {m:.2e} ms' for l, r, m in flags]
    if failed:
        lines += ['', '### Failed languages', ''] + [f'- {l}: {m}' for l, m in failed.items()]
    return '\n'.join(lines) + '\n', {'median_ms': med, 'raw_ms': raw, 'peak_rss_mib': rss,
                                     'flagged_invalid': flags, 'geomean_vs_c_julia': gm}


if __name__ == '__main__':
    d = json.load(open(sys.argv[1]))
    if 'suites' in d:
        d = d['suites']['eight-row']
    print(analyze(d['samples'], d['order'])[0])
