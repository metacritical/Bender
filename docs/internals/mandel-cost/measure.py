#!/usr/bin/env python3
"""AI-authored: full-process, balanced sequential observations; see protocol.md."""
import hashlib, json, os, random, re, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
EXPECTED = {200: hashlib.sha256((ROOT / 'bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()).hexdigest(), 1600: 'b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1'}
SEED = 20261118

def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def run(arm, n, phase, block, position, out):
    argv = [str(Path(arm['path']).resolve()), str(n)]
    started = time.perf_counter_ns()
    p = subprocess.run(['/usr/bin/time', '-l'] + argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=dict(os.environ, LC_ALL='C', BENDER_NO_PROFILE='1'))
    seconds = (time.perf_counter_ns() - started) / 1e9
    raw = p.stderr.decode('utf-8', errors='replace')
    counts = {}
    for field, label in [('instructions', 'instructions retired'), ('cycles', 'cycles elapsed')]:
        match = re.search(r'(\d+)\s+' + label, raw)
        counts[field] = int(match.group(1)) if match else None
    row = dict(phase=phase, block=block, position=position, arm=arm['name'], n=n, argv=argv, sha256=digest(argv[0]), output=hashlib.sha256(p.stdout).hexdigest(), exit_status=p.returncode, seconds=seconds, stderr=raw, **counts)
    out.write(json.dumps(row) + '\n'); out.flush(); os.fsync(out.fileno())
    if p.returncode or row['output'] != EXPECTED[n] or any(v is None for v in counts.values()):
        raise RuntimeError('failed observation: ' + json.dumps(row))

if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('usage: measure.py frozen-arms.json')
    arms = json.loads(Path(sys.argv[1]).read_text())['arms']
    assert len({a['name'] for a in arms}) == len(arms)
    for a in arms:
        assert digest(a['path']) == a['sha256'], a['name']
    outpath = HERE / 'raw.jsonl'
    with outpath.open('x') as out:
        meta = dict(phase='metadata', seed=SEED, expected=EXPECTED, arms=arms, uname=list(os.uname()), date=subprocess.check_output(['date', '-u']).decode().strip())
        out.write(json.dumps(meta) + '\n'); out.flush()
        for n in (200, 1600):
            for arm in arms:
                run(arm, n, 'parity' if n == 200 else 'warmup', -1, -1, out)
        order = list(arms); random.Random(SEED).shuffle(order)
        block = 0
        for repeat in range(2):
            for reverse in (False, True):
                for shift in range(len(order)):
                    rotated = order[shift:] + order[:shift]
                    if reverse: rotated.reverse()
                    for pos, arm in enumerate(rotated):
                        if digest(arm['path']) != arm['sha256']: raise RuntimeError('binary changed: ' + arm['name'])
                        run(arm, 1600, 'timed', block, pos, out)
                    block += 1
