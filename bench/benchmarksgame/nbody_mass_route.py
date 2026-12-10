"""AI-authored parser and opt-in diagnostic for the nbody mass strip."""
import re

MASS_LOAD = 'Bender nxls_el_ = nxls_e7_[nxls_ix_];'
PAIR_PC = {6:62,2:58}
REPORT = r'''
#include <stdio.h>
static unsigned long long nbody_mass_pairs, nbody_mass_sites[@SITES@];
static void __attribute__((destructor)) nbody_mass_report(void) {
    fprintf(stderr, "nbody-mass-work-v1 pairs=%llu", nbody_mass_pairs);
    for (unsigned i = 0; i < @SITES@; ++i)
        fprintf(stderr, " site%u=%llu", i, nbody_mass_sites[i]);
    fputc('\n', stderr);
}
'''

SYMBOL = rb'(nxls_nx_[0-9]+_[0-9]+)'
UINT = rb'(0|[1-9][0-9]{0,18})'
SPEC = re.compile(rb'loop-strip-spec-probe '+SYMBOL+rb' active='+UINT+
                  rb' range-refused='+UINT+rb' generic-active='+UINT+rb'\n')
ROUTE = re.compile(rb'loop-strip-probe '+SYMBOL+rb' refused='+UINT+
                   rb' exits='+UINT+rb' interrupts='+UINT+rb'\n')


def verify_records(raw,role,steps,label):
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
    if spec.get(symbol) != (steps,0,0) or route.get(symbol) != (0,steps,0):
        raise ValueError(f'{label}: mass strip did not complete the exact specialized route: '
                         f'{spec.get(symbol)!r} {route.get(symbol)!r}')
    return {'active':steps,'range_refused':0,'generic_active':0,'refused':0,'exits':steps,'interrupts':0}


def verify_work(raw,role,steps,sites,label):
    if sites not in PAIR_PC:
        raise ValueError(f'{label}: unsupported mass-load site count')
    work, routes = [], []
    for line in raw.splitlines(keepends=True):
        (work if line.startswith(b'nbody-mass-work-v1 ') else routes).append(line)
    counts = verify_records(b''.join(routes),role,steps,label)
    pairs = 10 * steps  # five bodies, one visit per unordered pair per step
    # Use exact per-site expectations, so compensating count drift cannot
    # masquerade as the correct aggregate load count.
    want = ('nbody-mass-work-v1 pairs='+str(pairs)+
            ''.join(f' site{i}={pairs}' for i in range(sites))+'\n').encode('ascii')
    if work != [want]:
        raise ValueError(f'{label}: exact mass pair/load-site record mismatch: {work!r}')
    return {**counts,'pairs':pairs,'load_site_hits':(pairs,)*sites}


def instrument(text,role,sites):
    from qualification_native import strip_bounds
    from qualification_runtime import replace_once

    start,end = strip_bounds(text,role,2)
    body = text[start:end]
    if body.count(MASS_LOAD) != sites:
        raise ValueError('mass backing-load count changed before instrumentation')
    parts = body.split(MASS_LOAD)
    body = ''.join(part+MASS_LOAD+f'\n  ++nbody_mass_sites[{i}];'
                   for i,part in enumerate(parts[:-1]))+parts[-1]
    pc = PAIR_PC[sites]
    after_store = f'NXLS_TICK(); NXLS_RETIRE({pc});'
    at = body.index(after_store)
    tail = body[max(0,at-900):at]
    if 'NXLS_ARRAY_PUT(s[6]' not in tail or f'goto nxls_xb_2_{pc}_;' not in tail:
        raise ValueError('mass strip final velocity store changed')
    body = replace_once(body,after_store,after_store+'\n++nbody_mass_pairs;')
    return replace_once(text[:start]+body+text[end:],'#include <string.h>\n',
                        '#include <string.h>\n'+REPORT.replace('@SITES@',str(sites)))


def verify_program(probe,steps,expected,label,sites):
    from qualification_runtime import check_output, run

    # Separate link with diagnostic counters; never substitute the ordinary
    # exact-output executable or a timing packet.
    app = probe.link('mass-route-probe',instrument(probe.text,probe.role,sites),strip_probe=True)
    result = run([app,str(steps)],probe.work,probe.env,timeout=240)
    diagnostic = result.stderr
    result.stderr = b''
    check_output(result,expected,label)
    counts = verify_work(diagnostic,probe.role,steps,sites,label)
    print(f'Nbody mass route {label}: {counts["active"]} specialized strip-2 entries, '
          f'{counts["exits"]} exits, {counts["pairs"]} completed pairs, '
          f'{sum(counts["load_site_hits"])} generated mass-load site hits')
