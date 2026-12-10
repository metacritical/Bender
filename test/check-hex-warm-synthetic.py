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
from hex_warm_synthetic import driver
from qualification_runtime import build_image, regression_cli, replace_once, run

BATCH = runpy.run_path(str(HERE/'check-hex-warm-batch.py'))
PORT_MARKERS = {'C':'c','Rust':'rust','Julia':'julia','SBCL':'sbcl'}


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


def check(bender, native, work, env):
    mode = os.environ.get('HEX_WARM_PORTS','0')
    need(mode in ('0','1'),'HEX_WARM_PORTS must be 0 or 1')
    tools = comparator_tools(env) if mode == '1' else None
    need(not env.get('HEX_WARM_CLOCK'),'synthetic replay does not accept a workload clock mode')
    valid = BATCH['inputs']()
    source, app = work/'hex-warm-synthetic.ben', work/'hex-warm-synthetic.img'
    original = HERE/'fixtures/hex-warm-batch.ben'
    source.write_text(replace_once(original.read_text(encoding='utf-8'),
        '(def measured (round-trip values))\n(assert (= warm measured))\n(printf "%d %d" (length values) measured)',
        '(for i 0 64 (assert (= warm (round-trip values))))\n'
        '(eprintf "hex-warm-v1 synthetic 64 125000 1000000000")\n'
        '(printf "%d %d" (length values) warm)'), encoding='utf-8')
    build_image(bender,source,app,work,env,native)
    # The parser's Bender AOT arm label supplies only the marker's unit rule,
    # not a claim about the CLI build's identity or executor admission.
    arms = {'bender-vm':[bender,'--no-jit',source],'bender-aot-stock':[app]}
    if tools is not None:
        ports = comparators(work,env,tools,transform=driver)
        arms.update({PORT_MARKERS[name]:argv for name,argv in ports.items()})
    for name in ('edges','batch','reversed','mutated'):
        raw,expected = valid[name]
        path = work/(name+'.input')
        path.write_bytes(raw)
        for arm,argv in arms.items():
            need(path.read_bytes() == raw,f'{name}: input drift before {arm}')
            verify(run([*argv,path],work,env),arm,expected)
            need(path.read_bytes() == raw,f'{name}: input drift after {arm}')
    print(f'Normalized hex synthetic replay: {4*len(arms)} exact checks and markers; '
          f'{len(arms)} arms; no workload clock or timing')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
