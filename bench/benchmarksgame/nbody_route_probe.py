"""AI-authored opt-in exact-codegen nbody final-store probes; not timing code."""
from qualification_native import NativeProbe, frame_bounds, strip_bounds
from qualification_runtime import replace_once

PROBE = r'''
#include <stdio.h>
#include <stdlib.h>
/* This single-threaded fixture calls advance once per input. */
static unsigned calls;
static unsigned bins[900][13];
static void route_start(void) { if (++calls > 900) abort(); }
static void route_event(unsigned bin) {
    if (!calls || bin >= 13) abort();
    ++bins[calls - 1][bin];
}
static void __attribute__((destructor)) route_report(void) {
    for (unsigned i = 0; i < calls; ++i) {
        fprintf(stderr, "advance-route %u", i);
        for (unsigned j = 0; j < 13; ++j) fprintf(stderr, " %u", bins[i][j]);
        fputc('\n', stderr);
    }
}
'''


def instrument(text, role, is_stock):
    drift = 69 if is_stock else 65
    pair_put = 62 if is_stock else 58
    drift_put = drift + 16
    edits = []
    for base, header, put, target in ((0, 2, pair_put, 6), (3, 7, pair_put, 6),
                                     (6, drift, drift_put, 3)):
        for offset, suffix in enumerate(("", "_g", "_b")):
            function = f"nxls_nx_{role}_{header}{suffix}"
            start, end = strip_bounds(text, role, header, suffix)
            body = text[start:end]
            anchor = f"NXLS_TICK(); NXLS_RETIRE({put});"
            pos = body.index(anchor)
            tail = body[max(0, pos-900):pos]
            if f"goto nxls_xb_{header}_{put}_;" not in tail or f"NXLS_ARRAY_PUT(s[{target}]" not in tail:
                raise ValueError(f"final-store anchor changed in {function}, PC {put}")
            body = replace_once(body, anchor, anchor + f"\nroute_event({base+offset});")
            edits.append((start, end, body))
    for start, end, body in sorted(edits, reverse=True):
        text = text[:start] + body + text[end:]
    start, end = frame_bounds(text, role)
    body = replace_once(text[start:end], "L0:;\n", "L0:;\nroute_start();\n")
    for event, pc in ((9, pair_put), (11, drift_put)):
        anchor = f"    NX_BOUNDARY({pc});\n  }} }}\nL{pc+1}:;"
        edit = (f"    route_event({event+1});\n    NX_BOUNDARY({pc});\n"
                f"  }}\n  route_event({event});\n}}\nL{pc+1}:;")
        body = replace_once(body, anchor, edit)
    return replace_once(text[:start]+body+text[end:], "#include <string.h>\n",
                        "#include <string.h>\n"+PROBE)


def route_images(bender, source, work, env, is_stock):
    probe = NativeProbe(bender, source, work, env, "advance")
    code = instrument(probe.text, probe.role, is_stock)
    return [("probe-enabled", [probe.link("probe-enabled", code)]),
            ("probe-disabled", [probe.link("probe-disabled", code, strip_off=True)])]


def verify_routes(stderr, count, disabled, label):
    bins = [0]*13
    pair, drift = (9, 11) if disabled else (0, 6)
    bins[pair], bins[drift] = 10, 5
    values = " ".join(map(str, bins))
    want = "".join(f"advance-route {i} {values}\n" for i in range(count)).encode()
    if stderr != want:
        raise ValueError(f"{label}: generated route histogram drift: {stderr[:350]!r}")
