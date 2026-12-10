#!/usr/bin/env python3
"""AI-authored clock-only capability diagnostic; never runs a benchmark."""
import json
import os
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent/'bench/micro'),str(HERE.parent/'bench/micro/extended')]
from hex_clock_probe import parse_probe
from hex_warm_ports import comparator_tools
from hex_warm_receipt import FLOOR_NS
from qualification_runtime import regression_cli, run

FIXTURES = HERE/'fixtures'


def checked(argv, work, env):
    result = run(argv,work,env,timeout=60)
    if result.returncode or result.stderr:
        raise ValueError(f'{argv[0]}: clock-only command exit {result.returncode}; {result.stderr[:1000]!r}')
    return result.stdout


def check(bender, native, work, env):
    if native:
        raise ValueError('clock probe observes the VM API; native AOT is not part of this diagnostic')
    if env.get('HEX_WARM_CLOCK') is not None:
        raise ValueError('clock probe does not accept a workload timing mode')
    ports = os.environ.get('HEX_WARM_PORTS','0')
    if ports not in ('0','1'):
        raise ValueError('HEX_WARM_PORTS must be 0 or 1')
    tools = comparator_tools(env) if ports == '1' else None
    # subprocess closes Make's jobserver descriptors. Remove the stale
    # flags rather than allowing Rust's resulting diagnostic in probe output.
    env.pop('MAKEFLAGS',None)
    env.pop('MFLAGS',None)
    reports = parse_probe(checked([bender,'--no-jit',FIXTURES/'hex-clock-probe.ben'],work,env),
                          ('bender-tuple','bender-double'),floor_ns=FLOOR_NS)
    if tools is not None:
        c, rust = work/'clock-c', work/'clock-rust'
        checked([tools['C'],'-std=c11','-O2','-Wall','-Wextra','-Werror',
                 FIXTURES/'hex-clock-probe.c','-o',c],work,env)
        checked([tools['Rust'],'--crate-name','hex_clock_probe','--edition=2021','-C','opt-level=3',
                 FIXTURES/'hex-clock-probe.rs','-o',rust],work,env)
        depot = work/'julia-depot'
        depot.mkdir()
        env.update(JULIA_DEPOT_PATH=str(depot),JULIA_LOAD_PATH='@stdlib',JULIA_NUM_THREADS='1')
        for arm,argv in (
            ('c',[c]), ('rust',[rust]),
            ('julia',[tools['Julia'],'--startup-file=no','--threads=1',FIXTURES/'hex-clock-probe.jl']),
            ('sbcl',[tools['SBCL'],'--noinform','--no-sysinit','--no-userinit','--script',
                     FIXTURES/'hex-clock-probe.lisp']),
        ):
            reports.update(parse_probe(checked(argv,work,env),(arm,),floor_ns=FLOOR_NS))
    print(json.dumps({'scope':'adjacent clock reads only; not a precision, throughput or quiet claim',
                      'comparators_requested':ports == '1','receipt_floor_ns':FLOOR_NS,
                      'clock_reports':reports,'workload_samples':0},indent=2))


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
