#!/usr/bin/env python3
"""AI-authored mixed integer/fractional carry and exact native route regression."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'bench/micro/extended'))
from qualification_native import NativeProbe
from qualification_runtime import build_image, check_output, regression_cli, run
from mixed_range_probe import LIMIT, instrument, verify

CORPUS = {
    'empty': (0, []), 'integral-first': (15, [1]*5), 'fraction-first': (15.5, [1]*5),
    'mid-loop': (15, [1, 1, 0.5, 1, -0.5, 1]), 'fraction-last': (15, [1, 1, 1, 1, 0.5]),
    'negative-half': (0, [-0.5, -1, -1, 0.5, 0]),
    'large-integer': (0, [9007199254740991, 1, -9007199254740991, 0]),
    'refusal-early': (0, [':bad', 1, 1]), 'refusal-mid': (15, [1, 1, 0.5, ':bad', 1]),
    'refusal-last': (15, [1, 1, 1, ':bad']), 'integral-again': (15, [1]*5),
}
CONTROLS = {
    'entry': (15.5, [1]*3, (2, 1, 1, 0, 0, 0), 'ggg', 'sss'),
    'fraction': (15, [1, 1, 0.5, 1, -0.5, 1], (2, 0, 2, 1, 0, 2), 'ssoggg', 'ggg'),
    'bad-read': (15, [1, 1, ':bad', 1], (3, 0, 0, 0, 1, 0), 'ss', 'sss'),
    'positive-limit': (0, [0, 0, LIMIT, 1], (3, 0, 0, 0, 0, 0), 'ssss', 'sss'),
    'negative-limit': (0, [0, 0, -LIMIT, 1], (3, 0, 0, 0, 0, 0), 'ssss', 'sss'),
    'positive-outside': (0, [0, 0, LIMIT+1, 1], (2, 0, 2, 1, 0, 2), 'ssog', 'ggg'),
    'negative-outside': (0, [0, 0, -LIMIT-1, 1], (2, 0, 2, 1, 0, 2), 'ssog', 'ggg'),
}


def invocation(label, start, offsets):
    return f'(check "{label}" {start} @[ '+ ' '.join(map(str, offsets))+'])'


def reference(label, start, offsets):
    # Integers and dyadics below are exact here (including 2**53 as a sum).
    saved = []
    error = False
    for x in offsets:
        if x == ':bad':
            error = True
            break
        start = (start+x) % 17
        saved.append(start)
    def number(x):
        return str(x).removesuffix('.0')
    v = number(start)
    result = (f'error "g-mixed@5:could not find method :+ for {v} or :r+ for :bad"'
              if error else f'dead {v}')
    cells = [*map(number, saved), *([':unused']*(len(offsets)-len(saved)))]
    return f'{label} {result} @[' + ' '.join(cells) + ']\n', saved


def check(bender, native, work, env):
    preamble = (HERE/'fixtures/native-mixed-range.ben').read_text(encoding='utf-8')
    done = '\n(os/exit 0)\n'
    many = work/'mixed-corpus.ben'
    many.write_text(preamble+'\n'.join(invocation(k, *v) for k, v in CORPUS.items())+done)
    sequence = work/'mixed-controls.ben'
    sequence.write_text(preamble+invocation('before',15,[1]*3)+'\n(case (get (dyn :args) 1)\n'
                        + '\n'.join(f'  "{k}" '+invocation(k,*v[:2]) for k,v in CONTROLS.items())
                        + '\n  (error "unknown mixed-range control"))\n'+invocation('after',15,[1]*3)+done)
    want = ''.join(reference(k,*v)[0] for k,v in CORPUS.items()).encode()
    many_img, seq_img = many.with_suffix('.img'), sequence.with_suffix('.img')
    build_image(bender, many, many_img, work, env, native)
    build_image(bender, sequence, seq_img, work, env, native)
    check_output(run([bender,'--no-jit',many],work,env), want, 'mixed corpus VM')
    for label, extra in (('default', {}), ('force', {'BENDER_NATIVE_FORCE_DEOPT':'1'}),
                         ('no refill', {'BENDER_QUANTUM_REFILL':'0'}),
                         ('heap and GC verify', {'BENDER_HEAP_VERIFY':'1','BENDER_GC_VERIFY':'1'})):
        check_output(run([many_img],work,{**env,**extra}),want,f'mixed corpus AOT {label}')
    if native:
        relink = NativeProbe(bender,sequence,work,env,'g-mixed')
        probe = relink.link('mixed-route',instrument(relink.text,relink.role))
    total = 0
    for name,(start,offs,guards,mid,after) in CONTROLS.items():
        row, vals = reference(name,start,offs)
        expected = (reference('before',15,[1]*3)[0]+row+reference('after',15,[1]*3)[0]).encode()
        for mode, argv in (('VM',[bender,'--no-jit',sequence]),('AOT',[seq_img])):
            check_output(run([*argv,name],work,env),expected,f'{name} {mode}')
        if native:
            stores = [(route,i,v) for tags,ns in (('sss',[16,0,1]),(mid,vals),(after,[16,0,1]))
                      for i,(route,v) in enumerate(zip(tags,ns))]
            if len(mid) != len(vals):
                raise ValueError(f'{name}: route fixture drift')
            for label, more in (('normal',{}),('forced',{'BENDER_NATIVE_FORCE_DEOPT':'1'})):
                result = run([probe,name],work,{**env,**more})
                if result.returncode or result.stdout != expected:
                    raise ValueError(f'{name} {label}: mixed-range probe result mismatch')
                verify(result.stderr,guards,stores,f'{name} {label}')
                total += len(stores)
    print('Mixed ranges: 11 corpus cases and 7 isolated controls exact in VM/AOT')
    if native:
        print(f'Mixed range probe: 14 exact guard sequences, {total} ordered generated store events')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__, check))
