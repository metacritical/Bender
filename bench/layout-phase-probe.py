#!/usr/bin/env python3
"""AI-authored timing half of bench/layout-phase-probe.sh (see there).

usage: layout-phase-probe.py OUTDIR ROUNDS ARM [ARM ...]
       layout-phase-probe.py --table OUTDIR ARM [ARM ...]

Arms are OUTDIR/arms/<ARM>/img/<image>. One discarded warmup round, then
ROUNDS timed rounds. Every round runs every workload on every arm, with the
arm order rotated per round and per workload and reversed on odd rounds. In
the warmup round every arm's stdout must equal the first arm's (parity).
Each run is wrapped in /usr/bin/time -l, which reports cycles elapsed and
instructions retired. Rounds that end with make or clang running are
counted and reported. No retries and no outlier removal.

The table gives, per workload and arm, the median cycles (M) and the median
per-round ratio cycles(arm)/cycles(first arm) with a bootstrap 95% CI
(seed 11, 2000 resamples): > 1 means the arm is slower. A trailing '+'
marks a credibly faster cell (CI upper < 1), '-' a credibly slower one
(CI lower > 1). Raw records are written to OUTDIR/results.json after every
round, the table to OUTDIR/table.txt.
"""
import hashlib, json, os, pathlib, random, statistics, subprocess, sys

def works_table(outdir, ttfx):
    logo = str(pathlib.Path(ttfx or '.') / 'ruby-port/logo.txt')
    t = ['--seed', '42', '--max-frames', '400', '--dump-frames', '--input-file', logo]
    fa = str(outdir / 'input-400000.fa')
    return {  # work: (image, args, stdin file or None, cwd)
        'mandelbrot': ('mandelbrot', ['1000'], None, None),
        'nbody': ('nbody', ['500000'], None, None),
        'spectralnorm': ('spectralnorm', ['1000'], None, None),
        'regex-redux': ('regex-redux', [], fa, None),
        'revcomp': ('revcomp', [], fa, None),
        'k-nucleotide': ('k-nucleotide', [], fa, None),
        'binary-trees': ('binary-trees', ['16'], None, None),
        'fannkuch': ('fannkuch', ['10'], None, None),
        'fasta': ('fasta', ['700000'], None, None),
        'mandelbrot-AB': ('mandelbrot-AB', ['1000'], None, None),
        'nbody-AB': ('nbody-AB', ['500000'], None, None),
        'spectralnorm-AB': ('spectralnorm-AB', ['1000'], None, None),
        'ttfx-expand': ('ttfx', t + ['expand'], None, ttfx),
        'ttfx-wipe': ('ttfx', t + ['wipe'], None, ttfx),
        'ttfx-expand-AB': ('ttfx-AB', t + ['expand'], None, ttfx),
        'ttfx-wipe-AB': ('ttfx-AB', t + ['wipe'], None, ttfx),
    }

ENV = dict(PATH='/usr/bin:/bin:/usr/sbin:/sbin', HOME=os.environ.get('HOME', '/tmp'), BENDER_NO_PROFILE='1',
           BENDER_LANES='0', LC_ALL='C', COLUMNS='80', LINES='24')

def run(outdir, table, arm, w, check):
    img, args, inp, cwd = table[w]
    exe = outdir / 'arms' / arm / 'img' / img
    stdin = open(inp, 'rb') if inp else subprocess.DEVNULL
    try:
        p = subprocess.run(['/usr/bin/time', '-l', str(exe), *args], cwd=cwd or str(outdir), stdin=stdin,
                           stdout=subprocess.PIPE if check else subprocess.DEVNULL, stderr=subprocess.PIPE,
                           env=ENV, timeout=600)
    finally:
        if inp: stdin.close()
    if p.returncode:
        raise SystemExit(f'{arm} {w} exit {p.returncode}: {p.stderr[-400:]!r}')
    ins = cyc = None
    for line in p.stderr.decode(errors='replace').splitlines():
        f = line.split()
        if line.strip().endswith('instructions retired'): ins = int(f[0])
        if line.strip().endswith('cycles elapsed'): cyc = int(f[0])
    if cyc is None:
        raise SystemExit('/usr/bin/time -l reported no cycles elapsed')
    return ins, cyc, hashlib.sha256(p.stdout).hexdigest() if check else None

def ci(xs):
    rng = random.Random(11)
    meds = sorted(statistics.median(rng.choice(xs) for _ in xs) for _ in range(2000))
    return statistics.median(xs), meds[49], meds[1949]

def table_text(recs, arms):
    works = list(dict.fromkeys(r['work'] for r in recs))
    ref = arms[0]
    by = {}
    for r in recs:
        by.setdefault((r['work'], r['arm']), {})[r['round']] = r['cyc']
    lines = [f'cycles ratio arm/{ref} (median of per-round ratios, bootstrap 95% CI; >1 = slower;'
             ' + credibly faster, - credibly slower)']
    head = '%-8s' % 'arm' + ''.join('%-30s' % w for w in works)
    lines += [head, '%-8s' % 'Mcyc' + ''.join('%-30s' % ('%s %.1f' % (ref, statistics.median(by[(w, ref)].values()) / 1e6))
                                             for w in works)]
    for a in arms:
        row = '%-8s' % a
        for w in works:
            b, c = by[(w, ref)], by[(w, a)]
            med, lo, hi = ci([c[k] / b[k] for k in sorted(c) if k in b])
            mark = '+' if hi < 1 else '-' if lo > 1 else ' '
            row += '%-30s' % ('%.4f [%.4f,%.4f]%s' % (med, lo, hi, mark))
        lines.append(row)
    return '\n'.join(lines)

def main():
    if sys.argv[1] == '--table':
        outdir, arms = pathlib.Path(sys.argv[2]), sys.argv[3:]
        print(table_text(json.loads((outdir / 'results.json').read_text()), arms))
        return
    outdir, rounds, arms = pathlib.Path(sys.argv[1]), int(sys.argv[2]), sys.argv[3:]
    table = works_table(outdir, os.environ.get('TTFX'))
    works = os.environ.get('WORKS', 'mandelbrot nbody regex-redux').split()
    ref, recs, busy = {}, [], 0
    for rnd in range(rounds + 1):
        for wi, w in enumerate(works):
            k = (rnd + wi) % len(arms)
            order = arms[k:] + arms[:k]
            if rnd % 2: order.reverse()
            for arm in order:
                ins, cyc, h = run(outdir, table, arm, w, rnd == 0)
                if rnd == 0:
                    if ref.setdefault(w, h) != h:
                        raise SystemExit(f'PARITY FAIL {arm} {w}')
                else:
                    recs.append(dict(arm=arm, work=w, round=rnd, ins=ins, cyc=cyc))
        b = subprocess.run(['pgrep', '-x', 'make|clang|cc1'], stdout=subprocess.DEVNULL).returncode == 0
        busy += b
        print(f'round {rnd} done' + (' (make/clang running at the end of the round)' if b else ''), flush=True)
        (outdir / 'results.json').write_text(json.dumps(recs))
    text = table_text(recs, arms) + f'\nrounds that ended with make/clang running: {busy} of {rounds + 1}'
    (outdir / 'table.txt').write_text(text + '\n')
    print(text)

if __name__ == '__main__':
    main()
