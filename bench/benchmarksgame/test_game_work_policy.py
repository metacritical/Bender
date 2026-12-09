#!/usr/bin/env python3
"""AI-authored regression for Game source review and comparison boundaries."""
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from game_work_policy import HERE, PINS, pins, report, verify_sources, verify_stdin


EXCLUSIONS = {
    **{('regex-redux', arm):'excluded-semantics' for arm in ('julia','sbcl','sbcl-best','c','rust')},
    ('binary-trees','julia'):'excluded-distinct-allocation',
    ('k-nucleotide','c'):'excluded-rules',
    **{(case,'c'):'separate-fp-variant' for case in ('mandelbrot','nbody','spectralnorm')},
}


def check(ok, reason):
    if not ok:
        raise AssertionError(reason)


def reject(fn, reason):
    try:
        fn()
    except ValueError as exc:
        check(reason in str(exc), f'expected {reason!r}, got {exc!r}')
    else:
        raise AssertionError(f'expected rejection: {reason}')


def main():
    result = report()
    counts = result['classifications']
    check(counts == {'logical-work':35, 'excluded-semantics':5, 'excluded-distinct-allocation':1,
                     'excluded-rules':1, 'separate-fp-variant':3},'unexpected eligibility counts')
    cells = {(case,arm): cell for case,row in result['rows'].items()
             for arm,cell in row['comparators'].items()}
    check(len(cells) == 45, 'missing comparison cell')
    for key, cell in cells.items():
        check(cell['classification'] == EXCLUSIONS.get(key,'logical-work'),f'unexpected class for {key}')
        check(set(cell) == {'port','classification','reason'},'advisory cells must not contain scores')
    with TemporaryDirectory(prefix='bender-game-work-policy-') as d:
        root = Path(d)
        for name in pins():
            p = root/name
            p.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(HERE/name,p)
        check(report(root) == result, 'report changed in relocated source tree')
        for target in ('ports/c/input.h', 'ports/julia/binary-trees.jl', 'sbcl-best/fannkuch.lisp',
                       'expected/perf/nbody.5000000.out'):
            p = root/target
            original = p.read_bytes()
            p.write_bytes(original+b'\n')
            reject(lambda:report(root),target)
            p.write_bytes(original)
        p = root/'sbcl-best/fannkuch.lisp'
        p.unlink()
        p.symlink_to(HERE/'sbcl-best/fannkuch.lisp')
        reject(lambda:report(root),'sbcl-best/fannkuch.lisp')
        p.unlink()
        reject(lambda:report(root),'sbcl-best/fannkuch.lisp')
        shutil.copyfile(HERE/'sbcl-best/fannkuch.lisp',p)
        inp = root/'fictional.fa'
        inp.write_bytes(b'>THREE\nACGT\n')
        reject(lambda:verify_stdin(inp,root),'stdin digest mismatch')
        pinfile = root/PINS.name
        lines = PINS.read_text().splitlines(keepends=True)
        pinfile.write_text(''.join(lines+lines[-1:]))
        reject(lambda:pins(pinfile),'invalid Game review pin')
        pinfile.write_text(''.join(lines[:-1]))
        reject(lambda:verify_sources(root,pinfile),'missing Game review pins')
    print('Game work policy: 70 reviewed pins, 45 advisory cells (35 conditional; 10 separate), 9 refusal controls')


if __name__ == '__main__':
    main()
