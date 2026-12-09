"""AI-authored exact-site LRU helper probe; generated diagnostic images only."""
import re

from qualification_native import NativeProbe, frame_bounds
from qualification_runtime import replace_once, run

SITES = (27,33)
PROBE = r'''
#include <stdio.h>
static unsigned long lru_route[2][3];
static void __attribute__((destructor)) lru_report(void) {
    for (unsigned i = 0; i < 2; ++i)
        fprintf(stderr, "lcg-site %u %lu %lu %lu\n", i ? 33 : 27,
                lru_route[i][0], lru_route[i][1], lru_route[i][2]);
}
'''


def instrument(probe):
    emitted = re.findall(r'^native-helper (\d+) (\d+) lcg-next callee=(\d+) code=(\d+)$',
                         probe.emission,re.M)
    if len(emitted) != 2 or [(r,int(pc)) for r,pc,_,_ in emitted] != [(probe.role,pc) for pc in SITES]:
        raise ValueError(f'LRU lcg-next emitter sites drifted: {emitted!r}')
    _,_,callee,helper = emitted[0]
    if emitted[1][2:] != (callee,helper):
        raise ValueError('put/get RNG sites no longer resolve the same helper')
    lo,hi = frame_bounds(probe.text,probe.role)
    frame = probe.text[lo:hi]
    branch = f'      if (nxhb_ > 0 && nx_hb_{callee}(nxhf_, nxargv_, &nxir_, &nxip_, (int64_t) nxhb_, &nxhg_)) {{'
    if frame.count(branch) != 2:
        raise ValueError('LRU helper call shape changed')
    for i,pc in enumerate(SITES):
        tick = f'\nL{pc}:;\nNX_TICK();'
        begin, end = frame.index(tick), frame.index(f'\nL{pc+1}:;')
        if begin >= end:
            raise ValueError(f'invalid LRU site bounds at PC {pc}')
        body = frame[begin:end]
        body = replace_once(body,tick,tick+f'\n++lru_route[{i}][0];')
        body = replace_once(body,branch,f'      if (nxhb_ > 0) ++lru_route[{i}][1];\n'
                            +branch+f'\n        ++lru_route[{i}][2];')
        frame = frame[:begin]+body+frame[end:]
    return replace_once(probe.text[:lo]+frame+probe.text[hi:], '#include <string.h>\n',
                        '#include <string.h>\n'+PROBE)


def check_routes(bender, source, work, env, cases):
    probe = NativeProbe(bender,source,work,env,'main',require_strips=False)
    image = probe.link('route-only',instrument(probe))
    for cap,n,want in cases:
        for forced in (False,True):
            child = {**env, 'BENDER_NATIVE_FORCE_DEOPT': '1' if forced else '0'}
            z = run([image,str(cap),str(n)],work,child,timeout=240)
            entered = 0 if forced else n
            expected = f'lcg-site 27 {n} {entered} {entered}\nlcg-site 33 0 0 0\n'.encode()
            if z.returncode or z.stdout != want or z.stderr != expected:
                raise ValueError(f'LRU {source.name} {cap}/{n} forced={forced}: route or output mismatch '
                                 f'(exit {z.returncode}, stderr {z.stderr[:550]!r})')
