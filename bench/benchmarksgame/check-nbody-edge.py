#!/usr/bin/env python3
"""AI-authored nbody native call-edge and strip witness; no timing."""
import os
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
EXT = HERE.parent/'micro/extended'
sys.path.insert(0,str(EXT))
from qualification_native import NativeProbe, frame_bounds
from qualification_runtime import regression_cli, replace_once, run

PROBE = r'''
#include <stdio.h>
static unsigned long edge_counts[5];
static void __attribute__((destructor)) report_nbody_edge(void) {
    fprintf(stderr, "nbody-edge %lu %lu %lu %lu %lu\n", edge_counts[0],
            edge_counts[1], edge_counts[2], edge_counts[3], edge_counts[4]);
}
'''
PC = 49


def instrument(probe):
    lo,hi = frame_bounds(probe.text,probe.role)
    frame = probe.text[lo:hi]
    start = frame.index(f'\nL{PC}:;')
    end = frame.index(f'\nL{PC+1}:;', start)
    site = f'    int nxcont_ = bender_native_edge_call(f, nxcallee_, nxargc_, d->bytecode + {PC}, &nxnpc_, &nxstep_);'
    body = replace_once(frame[start:end],site,site+'\n    ++edge_counts[(unsigned)nxcont_ < 4 ? nxcont_ : 4];')
    frame = frame[:start]+body+frame[end:]
    return replace_once(probe.text[:lo]+frame+probe.text[hi:],'#include <string.h>\n',
                        '#include <string.h>\n'+PROBE)


def counts(stderr, role):
    lines = stderr.splitlines()
    edge = []
    summaries, outcomes = {}, {}
    for line in lines:
        e = re.fullmatch(rb'nbody-edge (\d+) (\d+) (\d+) (\d+) (\d+)',line)
        if e:
            edge.append(tuple(map(int,e.groups())))
            continue
        m = re.fullmatch(rb'loop-strip-spec-probe (nxls_nx_\d+_\d+) active=(\d+) range-refused=(\d+) generic-active=(\d+)',line)
        if m:
            if m[1] in summaries:
                raise ValueError('duplicate strip specialization record')
            summaries[m[1]] = tuple(map(int,m.groups()[1:]))
            continue
        m = re.fullmatch(rb'loop-strip-probe (nxls_nx_\d+_\d+) refused=(\d+) exits=(\d+) interrupts=(\d+)',line)
        if not m or m[1] in outcomes:
            raise ValueError(f'unexpected or duplicate probe output: {line!r}')
        outcomes[m[1]] = tuple(map(int,m.groups()[1:]))
    keys = [f'nxls_nx_{role}_{pc}'.encode() for pc in (2,7,69)]
    if len(edge) != 1 or not all(k in summaries and k in outcomes for k in keys):
        raise ValueError('missing nbody edge or strip records')
    return edge[0], [summaries[k] for k in keys], [outcomes[k] for k in keys]


def check(bender,native,work,env):
    if not native:
        raise ValueError('nbody edge witness requires --native')
    full = os.environ.get('NBODY_EDGE_FULL','0')
    if full not in ('0','1'):
        raise ValueError('NBODY_EDGE_FULL must be 0 or 1')
    root = EXT/'nbody'
    probe = NativeProbe(bender,root/'bender/nbody.ben',work,env,'main')
    manifest = (work/'emit-native/native-executors.txt').read_text()
    roles = re.findall(r'^(\d+) advance$',manifest,re.M)
    if len(roles) != 1:
        raise ValueError('expected one advance executor')
    edge = f'native-continuation {probe.role} {PC} static'
    if (probe.emission.splitlines().count(edge) != 1 or len(re.findall(
            rf'^native-helper-skip {probe.role} {PC} advance callee={roles[0]} .+$',probe.emission,re.M)) != 1):
        raise ValueError('the static nbody main edge no longer binds to advance')
    image = probe.link('edge-probe',instrument(probe),strip_probe=True)
    for n in (1000,8000000) if full == '1' else (1000,):
        want = (root/'expected'/f'{n}_out').read_bytes()
        pair = []
        for off in (False,True):
            child = dict(env)
            # The kill switch tests presence, not whether its value is 1.
            child.pop('BENDER_NATIVE_NO_DIRECT_EDGE',None)
            if off:
                child['BENDER_NATIVE_NO_DIRECT_EDGE'] = '1'
            z = run([image,str(n)],work,child,timeout=240)
            if z.returncode or z.stdout != want:
                raise ValueError(f'N={n} direct-off={off}: exit/output mismatch: {z.stderr[:350]!r}')
            edge, strips, outcomes = counts(z.stderr,roles[0])
            refuse,done,interrupted,stop,invalid = edge
            # Allow at most one ordinary continuation at 8M, not at check size.
            max_stop = int(n == 8000000)
            if any((refuse,interrupted,invalid)) or done+stop != n or (off and done != 0) or (not off and stop > max_stop):
                raise ValueError(f'N={n} direct-off={off}: unexpected edge outcomes {edge}')
            if strips[0][0] < n or strips[2][0] != n or any(r or g for _,r,g in strips):
                raise ValueError(f'N={n} direct-off={off}: unexpected specialized strip outcomes {strips}')
            if any(interrupts or exits != active or refused > 1
                   for (refused,exits,interrupts),(active,_,_) in zip(outcomes,strips)):
                raise ValueError(f'N={n} direct-off={off}: unexpected strip exit records {outcomes}')
            pair.append((strips,outcomes))
            print(f'Nbody edge {n} direct-off={int(off)}: {done} direct, {stop} continuations; exact energy output')
        if pair[0] != pair[1]:
            raise ValueError(f'N={n}: direct-edge control changed specialized strip counts')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
