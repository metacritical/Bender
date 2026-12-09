"""AI-authored SHA schedule/round site and budget-reason checks, no timing."""
from qualification_native import NativeProbe, frame_bounds, strip_bounds
from qualification_runtime import replace_once, run

PROBE = r'''
#include <stdio.h>
#include <stdlib.h>
static unsigned long sha_hist[8][64], sha_frames, sha_refused;
static unsigned long sha_budget[64], sha_i53[64];
static void sha_add(unsigned route, double i) {
    if (!(i >= 0 && i < 64) || i != (unsigned)i || route >= 8) abort();
    ++sha_hist[route][(unsigned)i];
}
static void sha_branch(unsigned long *v, int64_t i, int32_t done, int32_t cap, int last) {
    if (i < 16 || i >= 64 || last < 0 || last > 1 || (v == sha_budget && done != cap-last)) abort();
    ++v[i];
}
static void __attribute__((destructor)) sha_report(void) {
    fprintf(stderr, "sha-frames %lu %lu\n", sha_frames, sha_refused);
    for (unsigned k = 0; k < 8; ++k) {
        fprintf(stderr, "sha-route %u", k);
        for (unsigned i = 0; i < 64; ++i) fprintf(stderr, " %lu", sha_hist[k][i]);
        fputc('\n', stderr);
    }
    for (unsigned i = 16; i < 64; ++i) if (sha_budget[i] || sha_i53[i])
        fprintf(stderr, "sha-branch %u %lu %lu\n", i, sha_budget[i], sha_i53[i]);
}
'''


def watch_budget(body, cap):
    body = replace_once(body, "nxls_cap_ = 256; nxls_last_ = 0;",
                        f"nxls_cap_ = {cap}; nxls_last_ = 0;")
    guard = "if (nxls_done_ > nxls_cap_ - nxls_last_ - 1) goto nxls_xb_24_68_;"
    proof = "if (!nxls_i53ok_(nxls_i68_d2_, INT64_C(9007194959773695), &nxls_i68_d2_l)) { "
    args = "nxls_d4_l, nxls_done_, nxls_cap_, nxls_last_"
    body = replace_once(body, proof, proof + f"sha_branch(sha_i53, {args}); ")
    return replace_once(body, guard,
                        guard.replace("goto", f"{{ sha_branch(sha_budget, {args}); goto") + " }")


def instrument(text, role, literal, cap):
    store, header, latch = (69, 82, 149) if literal else (67, 80, 142)
    edits = []
    for head, pc, base, index in ((24, store, 0, "nxls_d4_"),
                                  (header, latch-1, 4, "nxls_d11_ - 1.0")):
        for k, suffix in enumerate(("", "_g", "_b")):
            i, j = strip_bounds(text, role, head, suffix)
            body = text[i:j]
            anchor = f"NXLS_TICK(); NXLS_RETIRE({pc});"
            pos = body.index(anchor)
            if not base:
                preceding = body[max(0, pos-450):pos]
                ok = f"goto nxls_xb_24_{store}_;" in preceding and "NXLS_ARRAY_PUT(s[1]" in preceding
            else:
                preceding = body[max(0, pos-270):pos]
                increment = ("+ INT64_C(1);", "nxls_d11_ + 1.0", "nxls_d11_ + NXLS_OPAQUE(1.0)")
                ok = any(v in preceding for v in increment) and f"goto nxls_iter_{head}_;" in body[pos:pos+350]
            if not ok:
                raise ValueError(f"SHA route anchor changed at H{head} PC{pc} variant {suffix!r}")
            body = replace_once(body, anchor, anchor + f"\nsha_add({base+k}, {index});")
            if literal and head == 24 and not suffix:
                body = watch_budget(body, cap)
            edits.append((i, j, body))
    for i, j, body in sorted(edits, reverse=True):
        text = text[:i]+body+text[j:]
    i, j = frame_bounds(text, role)
    body = replace_once(text[i:j], "L0:;\n", "L0:;\n++sha_frames;\n")
    body = replace_once(body, f"    NX_BOUNDARY({store});\n  }} }}\nL{store+1}:;",
                        f"    ++sha_refused;\n    NX_BOUNDARY({store});\n  }}\n"
                        f"  sha_add(3, bender_unwrap_number(nxkey_));\n}}\nL{store+1}:;")
    body = replace_once(body, f"L{latch}:;\nNX_TICK();",
                        f"L{latch}:;\nsha_add(7, bender_unwrap_number(s[11])-1.0);\nNX_TICK();")
    return replace_once(text[:i]+body+text[j:], "#include <string.h>\n", "#include <string.h>\n"+PROBE)


def expected(count, disabled, handoff):
    bins = [[0]*64 for _ in range(8)]
    bins[3 if disabled else 0] = [0]*16 + [count]*48
    bins[7 if disabled else 4] = [count]*64
    tail = ""
    if handoff is not None:
        bins[0][handoff], bins[3][handoff] = 0, count
        tail = f"sha-branch {handoff} {count} 0\n"
    return (f"sha-frames {count} 0\n" + "".join(f"sha-route {i} {' '.join(map(str, row))}\n"
                                                for i, row in enumerate(bins)) + tail).encode()


def check_routes(bender, source, work, env, literal, args, stdout, blocks):
    folder = work/("literal-probe" if literal else "stock-probe")
    folder.mkdir()
    probe = NativeProbe(bender, source, folder, env, "process-block")
    cap256 = instrument(probe.text, probe.role, literal, 256)
    variants = [("enabled", cap256, False, 58 if literal else None),
                ("disabled", cap256, True, None)]
    if literal:
        variants += [(f"cap-{cap}", instrument(probe.text, probe.role, literal, cap), False, word)
                     for cap, word in ((250, 57), (257, None))]
    for name, code, off, handoff in variants:
        image = probe.link(name, code, strip_off=off)
        result = run([image], work, env, input_bytes=args)
        if result.returncode or result.stdout != stdout:
            raise ValueError(f"SHA probe {name}: exit/output mismatch ({result.returncode}): {result.stderr[:500]!r}")
        if result.stderr != expected(blocks, off, handoff):
            want = expected(blocks, off, handoff).splitlines()
            got = result.stderr.splitlines()
            mismatch = next((i for i, (a, b) in enumerate(zip(want, got)) if a != b), min(len(want), len(got)))
            raise ValueError(f"SHA probe {name}: route/branch count mismatch at line {mismatch+1}: {got[mismatch:mismatch+1]!r}")
    return len(variants)
