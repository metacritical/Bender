#!/usr/bin/env python3
"""AI-authored normalized hexadecimal batch correctness checks; no timing."""
from hashlib import sha256
import os
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent/'bench/micro/extended')]
from qualification_runtime import build_image, check_output, regression_cli, run
from hex_warm_ports import comparator_tools, comparators

FIXTURE = HERE/'fixtures'
PINS = {
    'edges':'8cb3d41c30e6c31369ac851ea65daa3175560ddf213193b9f2b98f51b4c608c8',
    'batch':'afc4e6d9cafa030993805a7b5b055c075e77735e8486d0fec53ee8a060e0a4ae',
    'reversed':'9038f0d2996be20ed8c8ba785d2f4a7d4c222160ee69e23f4376e50c10dc637f',
    'mutated':'71490246a53e77714755d800beff6cd084ea0337e0c7eff41a8ebd614963baae',
}
SUMS = {'edges':83580063550,'batch':1046152611483007,
        'reversed':1032580072284421,'mutated':1046156906450309}
INVALID = {
    'no-items':b'', 'empty-line':b'\n', 'extra-line':b'0\n\n', 'no-final-lf':b'0',
    'crlf':b'0\r\n', 'plus':b'+1\n', 'negative':b'-1\n', 'leading-zero':b'01\n',
    'float':b'1.0\n', 'space':b'1 \n', 'hex':b'0xff\n', 'nul':b'1\0\n',
    'nonascii':b'\xff\n', 'overflow':b'4294967296\n', 'oversized':b'0\n'*1001,
    'late-overflow':b'0\n'*999+b'4294967296\n',
}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def inputs():
    batch = (FIXTURE/'hex-warm-batch.input').read_bytes()
    need(re.fullmatch(rb'(?:(?:0|[1-9][0-9]{0,9})\n){1000}',batch) is not None,
         'invalid canonical batch grammar')
    lines = batch.splitlines(keepends=True)
    need(lines[0] == b'0\n','missing mutation anchor')
    cases = {'edges':b''.join(lines[:26]),'batch':batch,'reversed':b''.join(reversed(lines)),
             'mutated':b'4294967295\n'+b''.join(lines[1:]),'singleton':b'4294967295\n'}
    out = {}
    for name,raw in cases.items():
        if name in PINS:
            need(sha256(raw).hexdigest() == PINS[name],f'input drift: {name}')
        values = list(map(int,raw.splitlines()))
        need(all(0 <= v < 2**32 for v in values),f'bad UInt32 schedule: {name}')
        # Integer bit-length gives the hex width independently of either formatter.
        total = sum(i*v + max(1,(v.bit_length()+3)//4) for i,v in enumerate(values,1))
        need(total < 2**53 and (name not in SUMS or total == SUMS[name]),f'oracle drift: {name}')
        out[name] = raw,f'{len(values)} {total}\n'.encode('ascii')
    need(len({output for _,output in out.values()}) == len(out),'input mutation lost discrimination')
    return out


def check(bender, native, work, env):
    mode = os.environ.get('HEX_WARM_PORTS','0')
    need(mode in ('0','1'),'HEX_WARM_PORTS must be 0 or 1')
    tools = comparator_tools(env) if mode == '1' else None
    valid = inputs()
    source, app = FIXTURE/'hex-warm-batch.ben', work/'hex-warm-batch.img'
    build_image(bender,source,app,work,env,native)
    for case,(raw,_) in valid.items():
        (work/(case+'.input')).write_bytes(raw)
    for case,raw in INVALID.items():
        (work/(case+'.input')).write_bytes(raw)
    for arm,argv in (('VM',[bender,'--no-jit',source]),('AOT',[app])):
        for name,(_,oracle) in valid.items():
            check_output(run([*argv,work/(name+'.input')],work,env),oracle,f'{arm}/{name}')
        for name in INVALID:
            result = run([*argv,work/(name+'.input')],work,env)
            need(result.returncode == 1 and not result.stdout and b'invalid UInt32 input batch' in result.stderr,
                 f'{arm}/{name}: unexpected refusal {result.returncode}, {result.stderr[:300]!r}')
    if tools is not None:
        ports = comparators(work,env,tools)
        for name,(raw,oracle) in valid.items():
            path = work/(name+'.input')
            for arm,argv in ports.items():
                need(path.read_bytes() == raw,f'{name}: batch input changed before {arm}')
                check_output(run([*argv,path],work,env),oracle,f'{arm}/{name}')
                need(path.read_bytes() == raw,f'{name}: batch input changed after {arm}')
        print(f'Normalized hex comparator correctness: {len(valid)*len(ports)} exact outputs; '
              f'arms: {", ".join(ports)}; valid inputs only; no timing')
    print(f'Normalized hex batch ({"native" if native else "plain"} AOT): '
          f'{len(valid)*2} exact outputs and {len(INVALID)*2} input refusals; no timing')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
