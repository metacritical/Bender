"""AI-authored parser for standalone clock-probe diagnostics, not timings."""
from fractions import Fraction
import re

APIS = ('bender-tuple','bender-double','c','rust','julia','sbcl')
LINE = re.compile(rb'hex-clock-v1 ([a-z-]+) 2048 ([1-9][0-9]{0,9}) ([0-9]{1,20}(?:\.[0-9]{12})?) ([1-9][0-9]{0,3})\n')
RESOLUTION = re.compile(rb'hex-clock-res-v1 c ([1-9][0-9]{0,19})\n')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def parse_probe(raw, expected, *, floor_ns=100_000):
    """Return exact observed minimum steps; reject missing/unusable records."""
    require(isinstance(raw,bytes) and expected and len(set(expected)) == len(expected)
            and all(api in APIS for api in expected), 'invalid probe request')
    lines = raw.splitlines(keepends=True)
    require(len(lines) == len(expected) + ('c' in expected),'missing or extra clock records')
    cursor = iter(lines)
    out = {}
    for api in expected:
        match = LINE.fullmatch(next(cursor))
        require(match is not None and match[1].decode('ascii') == api,f'invalid clock record: {api}')
        hz, ticks, positive = int(match[2]),Fraction(match[3].decode('ascii')),int(match[4])
        expected_hz = 1_000_000 if api == 'sbcl' else 1_000_000_000
        require(hz == expected_hz and 0 < positive <= 2048,f'invalid clock unit or progress count: {api}')
        require(ticks.denominator == 1 or api == 'bender-double',f'fractional tick on integer clock: {api}')
        ns = ticks * 1_000_000_000 / hz
        require(0 < ns < floor_ns,f'no observed clock step below the receipt floor: {api}')
        out[api] = {'tick_hz':hz,'positive_deltas':positive,'min_positive_ns':str(ns)}
        if api == 'c':
            match = RESOLUTION.fullmatch(next(cursor))
            require(match is not None and int(match[1]) < floor_ns,'invalid or too coarse C advertised resolution')
            out[api]['advertised_resolution_ns'] = int(match[1])
    return out
