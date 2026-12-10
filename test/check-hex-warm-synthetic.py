#!/usr/bin/env python3
"""AI-authored synthetic repetition replay; never observes a workload clock."""
import os
from pathlib import Path
import runpy
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent/'bench/micro'),str(HERE.parent/'bench/micro/extended')]
from hex_warm_ports import comparator_tools, comparators
from hex_warm_receipt import parse_duration
from hex_warm_synthetic import driver, late_fault_driver
from qualification_runtime import build_image, regression_cli, replace_once, run

BATCH = runpy.run_path(str(HERE/'check-hex-warm-batch.py'))
PORT_MARKERS = {'C':'c','Rust':'rust','Julia':'julia','SBCL':'sbcl'}
REPEATS = '(for i 0 64 (assert (= warm (round-trip values))))'
LATE_REPEATS = '''(unless (= (values 0) 0) (os/exit 2))
(for i 0 64
  (when (= i 63) (put values 0 1))
  (unless (= warm (round-trip values))
    (unless (= i 63) (os/exit 2))
    (eprintf "hex-warm late-repeat rejected")
    (os/exit 3)))'''
LATE_MARKER = b'hex-warm late-repeat rejected\n'


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(result, arm, expected):
    need(result.returncode == 0 and result.stdout == expected,
         f'{arm}: synthetic output mismatch (exit {result.returncode}, {result.stderr[:240]!r})')
    need(parse_duration(arm,'synthetic',result.stderr) == 125_000,f'{arm}: wrong synthetic sentinel')
    try:
        parse_duration(arm,'monotonic',result.stderr)
    except ValueError:
        return
    raise ValueError(f'{arm}: synthetic record admissible as a real observation')


def build_arms(bender, native, work, env, tools, text, transform):
    work.mkdir()
    source, app = work/'hex-warm-synthetic.ben', work/'hex-warm-synthetic.img'
    source.write_text(text,encoding='utf-8')
    build_image(bender,source,app,work,env,native)
    # The parser's AOT label supplies only the unit rule, not build identity.
    arms = {'bender-vm':[bender,'--no-jit',source],'bender-aot-stock':[app]}
    if tools is not None:
        ports = comparators(work,env,tools,transform=transform)
        arms.update({PORT_MARKERS[name]:argv for name,argv in ports.items()})
    return arms


def late_refusals(bender, native, work, env, tools, text, raw):
    # Independently check the injected change: item 1 changes by one, and
    # both 0 and 1 format to a single hex digit, so the checksum rises by 1.
    need(raw.startswith(b'0\n'),'missing canonical first-item fault anchor')
    changed = b'1\n'+raw[2:]
    def checksum(data):
        return sum(i*v + max(1,(v.bit_length()+3)//4)
                   for i,v in enumerate(map(int,data.splitlines()),1))
    need(checksum(changed) == checksum(raw)+1,'late fault is not discriminating')
    arms = build_arms(bender,native,work,env,tools,replace_once(text,REPEATS,LATE_REPEATS),late_fault_driver)
    path = work/'batch.input'
    path.write_bytes(raw)
    for arm,argv in arms.items():
        need(path.read_bytes() == raw,f'{arm}: late fault input drift')
        result = run([*argv,path],work,env)
        need(result.returncode == 3 and result.stdout == b'' and result.stderr == LATE_MARKER,
             f'{arm}: expected final-repeat rejection, got exit {result.returncode}, '
             f'{result.stdout[:120]!r}, {result.stderr[:240]!r}')
        need(path.read_bytes() == raw,f'{arm}: late fault changed the input file')
    return len(arms)


def check(bender, native, work, env):
    mode = os.environ.get('HEX_WARM_PORTS','0')
    need(mode in ('0','1'),'HEX_WARM_PORTS must be 0 or 1')
    tools = comparator_tools(env) if mode == '1' else None
    need(not env.get('HEX_WARM_CLOCK'),'synthetic replay does not accept a workload clock mode')
    valid = BATCH['inputs']()
    original = HERE/'fixtures/hex-warm-batch.ben'
    text = replace_once(original.read_text(encoding='utf-8'),
        '(def measured (round-trip values))\n(assert (= warm measured))\n(printf "%d %d" (length values) measured)',
        REPEATS+'\n'
        '(eprintf "hex-warm-v1 synthetic 64 125000 1000000000")\n'
        '(printf "%d %d" (length values) warm)')
    ordinary = work/'ordinary'
    regular_env = dict(env)
    arms = build_arms(bender,native,ordinary,regular_env,tools,text,driver)
    for name in ('edges','batch','reversed','mutated'):
        raw,expected = valid[name]
        path = ordinary/(name+'.input')
        path.write_bytes(raw)
        for arm,argv in arms.items():
            need(path.read_bytes() == raw,f'{name}: input drift before {arm}')
            verify(run([*argv,path],ordinary,regular_env),arm,expected)
            need(path.read_bytes() == raw,f'{name}: input drift after {arm}')
    refused = late_refusals(bender,native,work/'late-fault',dict(env),tools,text,valid['batch'][0])
    print(f'Normalized hex synthetic replay: {4*len(arms)} exact checks and markers; '
          f'{refused} final-repeat refusals; {len(arms)} arms; no workload clock or timing')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
