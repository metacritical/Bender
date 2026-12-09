#!/usr/bin/env python3
"""AI-authored Game fannkuch logical-work and checked-output regression."""
import os
from pathlib import Path
import sys

from game_fannkuch_reference import trace, witness

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from game_correctness_ports import port_commands, with_argument

# Oracle totals, not dynamic counts in the stock programs.
ANCHORS = {7:(5040,18508,35610,720,16), 10:(3628800,22169434,57996463,362880,38)}
WORK_FIELDS = ('permutations','flips','pair_swaps','zero_flip','max_flips')


def observe(source):
    anchor = '  (var checksum 0.0)'
    source = replace_once(source,anchor,anchor+'\n  (var ordinal 0)')
    anchor = '    (def flips (count-flips q perm1))'
    return replace_once(source,anchor,anchor+'''
    # AI-authored bounded trace of completed flip calls, before next rotation.
    (eprint ordinal " " flips " " (string/join (map string perm1) ","))
    (++ ordinal)''')


def check(bender, native, work, env):
    flag = os.environ.get('FANNKUCH_PORTS','0')
    if flag not in ('0','1'):
        raise ValueError('FANNKUCH_PORTS must be 0 or 1')
    src, app = HERE/'fannkuch.ben', work/'fannkuch.img'
    build_image(bender,src,app,work,env,native)
    stock = {'VM':[bender,'--no-jit',src], 'AOT':[app]}
    if flag == '1':
        stock.update(port_commands('fannkuch',work,env))
    probe, probe_app = work/'trace.ben', work/'trace.img'
    probe.write_text(observe(src.read_text(encoding='utf-8')),encoding='utf-8')
    build_image(bender,probe,probe_app,work,env,native)
    trace_arms = {'VM':[bender,'--no-jit',probe], 'AOT':[probe_app]}
    outputs = traces = 0
    for n in (*range(1,9),10):
        expected, totals = witness(n)
        if n in ANCHORS:
            path = 'fannkuch.7.out' if n == 7 else 'perf/fannkuch.10.out'
            if expected != (HERE/'expected'/path).read_bytes():
                raise ValueError(f'N={n}: independent canonical reference differs')
            if tuple(totals[key] for key in WORK_FIELDS) != ANCHORS[n]:
                raise ValueError(f'N={n}: independent logical work summary differs')
        for arm, argv in stock.items():
            result = run(with_argument(arm,argv,n),work,env,timeout=180)
            check_output(result,expected,f'N={n} {arm}')
            outputs += 1
        if n <= 7:
            rows = []
            for ordinal, permutation, flips in trace(n):
                digits = ','.join(map(str,permutation))
                rows.append(f'{ordinal} {flips} {digits}\n')
            seen = ''.join(rows).encode('ascii')
            for kind, argv in trace_arms.items():
                z = run([*argv,str(n)],work,env,timeout=90)
                if z.returncode or z.stdout != expected or z.stderr != seen:
                    raise ValueError(f'N={n} {kind}: trace mismatch (exit {z.returncode}, stderr {z.stderr[:160]!r})')
                traces += len(rows)
    print(f'Game fannkuch: {outputs} exact stock outputs, {traces:,} exact bounded permutation/flip rows')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
