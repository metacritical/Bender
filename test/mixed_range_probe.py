"""AI-authored generated guard and store witnesses for the mixed-range fixture."""
import re

from qualification_native import frame_bounds, strip_bounds
from qualification_runtime import replace_once

LIMIT = 9007199254740974
PROBE = r'''
#include <stdio.h>
#include <stdlib.h>
static unsigned used, body_fail, read_exit, sticky, entry_fail, special, generic;
static struct { char route; int index; double value; } events[40];
static void observe(char route, double i, Bender value) {
    if (used >= 40 || !(i >= 0 && i < 16) || i != (int)i || !bender_checktype(value,BENDER_NUMBER)) abort();
    events[used].route = route;
    events[used].index = (int)i;
    events[used++].value = bender_unwrap_number(value);
}
static void __attribute__((destructor)) dump_mixed(void) {
    fprintf(stderr,"mixed-guard %u %u %u %u %u %u\n",special,entry_fail,generic,body_fail,read_exit,sticky);
    for (unsigned i = 0; i < used; ++i)
        fprintf(stderr,"mixed-store %c %d %.17g\n",events[i].route,events[i].index,events[i].value);
}
'''


def guard_sites(body, fn, tag):
    if tag == 's':
        proof = (f'if (!nxls_i53ok_(nxls_d8_, INT64_C({LIMIT}), &nxls_d8_l)) '
                 f'{{ __atomic_store_n(&{fn}_spec_, 0, __ATOMIC_RELAXED); goto nxls_xb_2_7_; }}')
        body = replace_once(body, proof, proof.replace('{ __atomic_store', '{ ++body_fail; __atomic_store'))
        check = f'if (!__atomic_load_n(&{fn}_spec_, __ATOMIC_RELAXED))'
        fallback = f'return {fn}_g(s, d, nxls_counts_, f, nxls_pc_);'
        body = replace_once(body, f'{check} {fallback}', f'{check} {{ ++sticky; {fallback} }}')
        anchor = f'{fn}_spec_probe_[1]++;\n#endif\n{fallback}'
        if body.count(anchor) != 3:
            raise ValueError('mixed-range entry guard sites changed')
        body = body.replace(anchor, anchor.replace('#endif\n', '#endif\n++entry_fail;\n'))
        body = replace_once(body, 'nxls_xb_2_4_:;', 'nxls_xb_2_4_:;\n++read_exit;')
    if tag in 'sg':
        k = 0 if tag == 's' else 2
        marker = f'if (!nxls_probed_) {{ nxls_probed_ = 1; {fn}_spec_probe_[{k}]++; }}\n#endif'
        # Invoke our own one-per-call flag even without stock probe macro.
        extra = 'special' if tag == 's' else 'generic'
        body = replace_once(body, 'nxls_top_2_:;', 'int observed_active = 0;\nnxls_top_2_:;')
        body = replace_once(body, marker, marker + f'\nif (!observed_active) {{ observed_active = 1; ++{extra}; }}')
    return body


def instrument(text, role):
    fn = f'nxls_nx_{role}_2'
    edits = []
    for suffix, tag in (('', 's'), ('_g', 'g'), ('_b', 'b')):
        i, j = strip_bounds(text, role, 2, suffix)
        body = guard_sites(text[i:j], fn, tag)
        put = '  ((Bender *)nxls_e2_)[nxls_ix_] = bender_wrap_number(nxls_d4_);'
        body = replace_once(body, put, put + f"\n  observe('{tag}', nxls_ix_, bender_wrap_number(nxls_d4_));")
        fallback = re.findall(r'^if \(!NXLS_ARRAY_PUT\(s\[2\],[^;]+goto nxls_xb_2_8_;$', body, re.M)
        if len(fallback) != 1:
            raise ValueError('mixed-range PC8 helper anchor changed')
        body = replace_once(body, fallback[0], fallback[0]+'\n  abort(); /* unexpected non-direct store */')
        edits.append((i, j, body))
    for i, j, body in sorted(edits, reverse=True):
        text = text[:i]+body+text[j:]
    i, j = frame_bounds(text, role)
    body = replace_once(text[i:j], '    NX_BOUNDARY(8);\n  } }\nL9:;',
                        "    observe('x', bender_unwrap_number(nxkey_), nxval_);\n"
                        "    NX_BOUNDARY(8);\n  }\n  observe('o', bender_unwrap_number(nxkey_), nxval_);\n}\nL9:;")
    return replace_once(text[:i]+body+text[j:], '#include <string.h>\n', '#include <string.h>\n'+PROBE)


def verify(stderr, guards, expected_stores, label):
    lines = stderr.decode().splitlines()
    wanted = 'mixed-guard ' + ' '.join(map(str, guards))
    if not lines or lines[0] != wanted or len(lines) != 1+len(expected_stores):
        raise ValueError(f'{label}: native guard or event count mismatch: {lines[:2]!r}')
    for l, event in zip(lines[1:], expected_stores):
        m = re.fullmatch(r'mixed-store ([sgo]) (\d+) ([-+0-9.e]+)', l)
        if not m or (m[1], int(m[2]), float(m[3])) != event:
            raise ValueError(f'{label}: store mismatch: wanted {event}, got {l!r}')
