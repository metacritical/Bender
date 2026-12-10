"""AI-authored parser and opt-in diagnostic for the nbody mass strip."""
import re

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


def verify_program(probe,steps,expected,label):
    from qualification_runtime import check_output, run

    # Separate link with diagnostic counters; never substitute the ordinary
    # exact-output executable or a timing packet.
    app = probe.link('mass-route-probe',probe.text,strip_probe=True)
    result = run([app,str(steps)],probe.work,probe.env,timeout=240)
    diagnostic = result.stderr
    result.stderr = b''
    check_output(result,expected,label)
    counts = verify_records(diagnostic,probe.role,steps,label)
    print(f'Nbody mass route {label}: {counts["active"]} specialized strip-2 entries, '
          f'{counts["exits"]} exits, no fallback or interrupt')
