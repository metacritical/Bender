#!/usr/bin/env python3
"""AI-authored untimed bare-hex contract, with exact bytes and error parity."""
from pathlib import Path
import random
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'bench/micro/extended'))
from qualification_runtime import build_image, check_output, regression_cli, run


BAD = ('-1','-0.5','0.5','1.25','9007199254740994','18446744073709551616',
       'math/nan','math/inf','(- math/inf)','"18446744073709551616"','"-1"',
       '"not-number"','nil',':keyword','@"123"','@[]')


def corpus():
    rng = random.Random(1776)
    values = {0,1,2**53-1,2**53} | {2**k+d for k in range(4,53,4) for d in (-1,0,1)}
    values.update(rng.getrandbits(32) for _ in range(4096))
    good = [(str(v),v) for v in sorted(values)]
    good += [('-0.0',0),('(int/s64 -1)',2**64-1),('(int/s64 -16)',2**64-16),
             ('(int/u64 "18446744073709551615")',2**64-1),
             ('"18446744073709551615"',2**64-1),('"0x10"',16),('"42"',42)]
    for k in range(4,64,4):
        good.extend((f'(int/u64 "{v}")',v) for v in (2**k-1,2**k,2**k+1))
    # Put values in small chunks: the fixture tests formatting, not limits
    # on a single literal or maximum function bytecode size.
    body = [r'''(defn emit [v]
  (print (string/format "%x" v) "|" (string/format "%X" v)))
(defn caught [fmt & args]
  (try (do (string/format fmt #@args) nil) ([msg] msg)))
(defn refuse [v]
  (each pair [["%x" "%1x"] ["%X" "%1X"]]
    (def want (caught (pair 1) v))
    (assert (string? want) "legacy control must reject")
    (assert (= want (caught (pair 0) v)) "bare error differs from legacy")
    (print "rejected")))''']
    expected = []
    for i in range(0,len(good),64):
        chunk = good[i:i+64]
        body.append('(each v ['+' '.join(expr for expr,_ in chunk)+'] (emit v))')
        expected.extend(f'{v:x}|{v:X}' for _,v in chunk)
    for expr in BAD:
        body.append(f'(refuse {expr})')
    expected.extend(['rejected']*(2*len(BAD)))
    body.append(r'''(assert (= "abc" (string/format "%x" 2748 :ignored)))
(assert (= "00000abc|0XABC|+7|0.50" (string/format "%08x|%#X|%+d|%.2f" 2748 2748 7 0.5)))
(assert (= "x" (string/format "x\0y%x" 15)))
(assert (= "not enough values for format" (caught "%x")))
(assert (= "FF" (string (buffer/format @"" "%X" 255))))
(print "generic-path controls")
(os/exit 0)''')
    expected.append('generic-path controls')
    return '\n'.join(body)+'\n', ('\n'.join(expected)+'\n').encode('ascii'), len(good)


def check(bender,native,work,env):
    text, expected, good = corpus()
    source, app = work/'hex.ben', work/'hex.img'
    source.write_text(text,encoding='utf-8')
    build_image(bender,source,app,work,env,native)
    for scratch in ('0','1'):
        child = {**env,'BENDER_SCRATCH_BUFFERS':scratch}
        for arm, cmd in (('VM',[bender,'--no-jit',source]),('AOT',[app])):
            z = run(cmd,work,child,timeout=90)
            check_output(z,expected,f'bare hex {arm} scratch={scratch}')
    print(f'Bare hex: {good:,} exact lower/upper pairs and {2*len(BAD)} rejection checks per VM/AOT scratch mode')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
