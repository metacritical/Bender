"""AI-authored parser and opt-in diagnostic for the nbody mass strip."""
import re

MASS_LOAD = 'Bender nxls_el_ = nxls_e7_[nxls_ix_];'
PAIR_PC = {6:62,2:58}
MASS_FRAME_PC = {6:(28,34,40,46,52,58), 2:(27,43)}
FRAME_LOAD = 'Bender nxav_ = nxa_->data[nxai_];'
REPORT = r'''
#include <stdio.h>
static unsigned long long nbody_mass_pairs, nbody_mass_sites[@SITES@], nbody_mass_frame_pairs, nbody_mass_inner_pairs;
static unsigned long long nbody_mass_frame_loads[@SITES@], nbody_mass_inner_loads[@SITES@];
static void __attribute__((destructor)) nbody_mass_report(void) {
    fprintf(stderr, "nbody-mass-work-v1 pairs=%llu", nbody_mass_pairs);
    for (unsigned i = 0; i < @SITES@; ++i)
        fprintf(stderr, " site%u=%llu", i, nbody_mass_sites[i]);
    fputc('\n', stderr);
    fprintf(stderr, "nbody-mass-frame-v1 pairs=%llu inner=%llu\n", nbody_mass_frame_pairs, nbody_mass_inner_pairs);
    fputs("nbody-mass-cont-load-v1", stderr);
    for (unsigned i = 0; i < @SITES@; ++i)
        fprintf(stderr, " inner%u=%llu frame%u=%llu", i, nbody_mass_inner_loads[i], i, nbody_mass_frame_loads[i]);
    fputc('\n', stderr);
}
'''

SYMBOL = rb'(nxls_nx_[0-9]+_[0-9]+)'
UINT = rb'(0|[1-9][0-9]{0,18})'
SPEC = re.compile(rb'loop-strip-spec-probe '+SYMBOL+rb' active='+UINT+
                  rb' range-refused='+UINT+rb' generic-active='+UINT+rb'\n')
ROUTE = re.compile(rb'loop-strip-probe '+SYMBOL+rb' refused='+UINT+
                   rb' exits='+UINT+rb' interrupts='+UINT+rb'\n')


def verify_records(raw,role,steps,label,*,resumed=False):
    if not isinstance(role,str) or not re.fullmatch(r'[0-9]+',role) or type(steps) is not int or steps <= 0:
        raise ValueError(f'{label}: invalid mass route identity or step count')
    spec, route = {}, {}
    for line in raw.splitlines(keepends=True):
        match = SPEC.fullmatch(line)
        records = spec
        if match is None:
            match = ROUTE.fullmatch(line)
            records = route
        if match is None or match[1] in records:
            raise ValueError(f'{label}: unexpected or duplicate mass route record: {line[:160]!r}')
        records[match[1]] = tuple(map(int,match.groups()[1:]))
    symbol = f'nxls_nx_{role}_2'.encode('ascii')
    entries = steps + int(resumed)
    if spec.get(symbol) != (entries,0,0) or route.get(symbol) != (int(resumed),entries,0):
        raise ValueError(f'{label}: mass strip did not complete the exact specialized route: '
                         f'{spec.get(symbol)!r} {route.get(symbol)!r}')
    return {'active':entries,'range_refused':0,'generic_active':0,
            'refused':int(resumed),'exits':entries,'interrupts':0}


def verify_work(raw,role,steps,sites,label):
    if sites not in PAIR_PC:
        raise ValueError(f'{label}: unsupported mass-load site count')
    work, frame, cont_loads, routes = [], [], [], []
    for line in raw.splitlines(keepends=True):
        if line.startswith(b'nbody-mass-work-v1 '):
            work.append(line)
        elif line.startswith(b'nbody-mass-frame-v1 '):
            frame.append(line)
        elif line.startswith(b'nbody-mass-cont-load-v1 '):
            cont_loads.append(line)
        else:
            routes.append(line)
    # On the checked full-size stock path, one decline leaves one pair in
    # the generated frame and two in the separate inner strip. Prove both
    # counters, rather than treating missing outer work as a tolerance.
    resumed = frame == [b'nbody-mass-frame-v1 pairs=1 inner=2\n'] and sites == 6 and steps in (5_000_000,8_000_000)
    if frame not in ([],[b'nbody-mass-frame-v1 pairs=0 inner=0\n']) and not resumed:
        raise ValueError(f'{label}: unexpected generated-frame pair record: {frame!r}')
    counts = verify_records(b''.join(routes),role,steps,label,resumed=resumed)
    pairs = 10 * steps - (3 if resumed else 0)
    # Use exact per-site expectations, so compensating count drift cannot
    # masquerade as the correct aggregate load count.
    want = ('nbody-mass-work-v1 pairs='+str(pairs)+
            ''.join(f' site{i}={pairs}' for i in range(sites))+'\n').encode('ascii')
    if work != [want]:
        raise ValueError(f'{label}: exact mass pair/load-site record mismatch: {work!r}')
    result = {**counts,'pairs':pairs,'load_site_hits':(pairs,)*sites}
    if frame:
        frame_pairs, inner_pairs = int(resumed), 2*int(resumed)
        expected = ('nbody-mass-cont-load-v1'+''.join(
            f' inner{i}={inner_pairs} frame{i}={frame_pairs}' for i in range(sites))+'\n').encode('ascii')
        if cont_loads != [expected]:
            raise ValueError(f'{label}: continuation mass-load record mismatch: {cont_loads!r}')
        result.update(frame_pairs=frame_pairs,inner_pairs=inner_pairs,
                      inner_load_site_hits=(inner_pairs,)*sites,frame_load_site_hits=(frame_pairs,)*sites)
    elif cont_loads:
        raise ValueError(f'{label}: continuation loads without pair record')
    return result


def count_strip_loads(body,sites,counter):
    if body.count(MASS_LOAD) != sites:
        raise ValueError(f'{counter}: mass backing-load count changed before instrumentation')
    parts = body.split(MASS_LOAD)
    return ''.join(part+MASS_LOAD+f'\n  ++{counter}[{i}];'
                   for i,part in enumerate(parts[:-1]))+parts[-1]


def count_frame_loads(body,sites):
    from qualification_runtime import replace_once

    for i,pc in enumerate(MASS_FRAME_PC[sites]):
        old = f'L{pc}:;\nNX_TICK();\n{{ Bender nxcallee_ = s[7];'
        start = body.index(old)
        end = body.index(f'\nL{pc+1}:;',start)
        block = body[start:end]
        slot = 16 if sites == 2 and i == 0 else 20
        assignment = f'        s[{slot}] = nxav_;'
        anchor = f'{FRAME_LOAD}\n        if (bender_native_poll(1)) {{ NX_EXIT({pc}, BENDER_NATIVE_INTERRUPT); }}\n{assignment}'
        # Only the in-bounds, post-poll array branch commits these values;
        # a container helper, other callable type or VM exit does not count.
        block = replace_once(block,anchor,anchor+f'\n        ++nbody_mass_frame_loads[{i}];')
        body = body[:start]+block+body[end:]
    return body


def instrument(text,role,sites):
    from qualification_native import frame_bounds, strip_bounds
    from qualification_runtime import replace_once

    start,end = strip_bounds(text,role,2)
    body = count_strip_loads(text[start:end],sites,'nbody_mass_sites')
    pc = PAIR_PC[sites]
    after_store = f'NXLS_TICK(); NXLS_RETIRE({pc});'
    at = body.index(after_store)
    tail = body[max(0,at-900):at]
    if 'NXLS_ARRAY_PUT(s[6]' not in tail or f'goto nxls_xb_2_{pc}_;' not in tail:
        raise ValueError('mass strip final velocity store changed')
    body = replace_once(body,after_store,after_store+'\n++nbody_mass_pairs;')
    text = text[:start]+body+text[end:]
    # Follow the same final-store seam in the separate inner strip, then
    # the generated frame. Neither count is attributed to the outer strip.
    start,end = strip_bounds(text,role,7)
    body = count_strip_loads(text[start:end],sites,'nbody_mass_inner_loads')
    body = replace_once(body,after_store,after_store+'\n++nbody_mass_inner_pairs;')
    text = text[:start]+body+text[end:]
    start,end = frame_bounds(text,role)
    anchor = f'    NX_BOUNDARY({pc});\n  }} }}\nL{pc+1}:;'
    edit = f'    NX_BOUNDARY({pc});\n  }}\n  ++nbody_mass_frame_pairs;\n}}\nL{pc+1}:;'
    body = replace_once(text[start:end],anchor,edit)
    body = count_frame_loads(body,sites)
    return replace_once(text[:start]+body+text[end:],'#include <string.h>\n',
                        '#include <string.h>\n'+REPORT.replace('@SITES@',str(sites)))


def verify_program(probe,oracles,label,sites):
    from qualification_runtime import check_output, run

    # Separate link with diagnostic counters; never substitute the ordinary
    # exact-output executable or a timing packet.
    app = probe.link('mass-route-probe',instrument(probe.text,probe.role,sites),strip_probe=True)
    for steps,oracle in oracles.items():
        case = f'{label}/{steps}'
        result = run([app,str(steps)],probe.work,probe.env,timeout=240)
        diagnostic = result.stderr
        result.stderr = b''
        check_output(result,oracle.read_bytes(),case)
        counts = verify_work(diagnostic,probe.role,steps,sites,case)
        if 'frame_pairs' not in counts:
            raise ValueError(f'{case}: generated-frame counter missing')
        print(f'Nbody mass route {case}: {counts["active"]} specialized strip-2 entries, '
              f'{counts["exits"]} exits, {counts["refused"]} refusals, '
              f'{counts["pairs"]} outer + {counts["inner_pairs"]} inner + {counts["frame_pairs"]} frame pairs, '
              f'{sum(counts["load_site_hits"])} outer + {sum(counts["inner_load_site_hits"])} inner + '
              f'{sum(counts["frame_load_site_hits"])} frame mass-load site hits')
