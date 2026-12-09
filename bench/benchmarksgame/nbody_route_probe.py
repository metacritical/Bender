"""AI-authored opt-in exact-codegen nbody final-store probes; not timing code."""
import os
import platform
import re
import shutil

from qualification_runtime import ROOT, replace_once, run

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
            starts = list(re.finditer(rf"^static .* int32_t {function}\(Bender \*s,", text, re.M))
            if len(starts) != 1:
                raise ValueError(f"expected emitted strip {function}; review route gate")
            start = starts[0].start()
            end = text.index("#undef NXLS_BYTES", start)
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
    start = text.index(f"static BenderNativeStep nx_{role}(")
    end = text.index(f"static const BenderNativeCode nx_{role}_code", start)
    body = replace_once(text[start:end], "L0:;\n", "L0:;\nroute_start();\n")
    for event, pc in ((9, pair_put), (11, drift_put)):
        anchor = f"    NX_BOUNDARY({pc});\n  }} }}\nL{pc+1}:;"
        edit = (f"    route_event({event+1});\n    NX_BOUNDARY({pc});\n"
                f"  }}\n  route_event({event});\n}}\nL{pc+1}:;")
        body = replace_once(body, anchor, edit)
    return replace_once(text[:start]+body+text[end:], "#include <string.h>\n",
                        "#include <string.h>\n"+PROBE)


def route_images(bender, source, work, env, is_stock):
    cc = shutil.which(env.get("CC", "cc"), path=env.get("PATH"))
    if not cc:
        raise ValueError("route probe needs CC to name one C compiler executable")
    include = [f"-I{ROOT/'build'}", f"-I{ROOT/'src/include'}", f"-I{ROOT/'src/conf'}"]
    cap = run([cc, *include, "-dM", "-E", "-x", "c", ROOT/"test/native-int-ranges-support.h"], work, env)
    if cap.returncode:
        raise ValueError(f"checking strip compiler/header support failed: {cap.stderr[-800:]!r}")
    if b"#define BENDER_TEST_INT_RANGES_SUPPORTED 1" not in cap.stdout.splitlines():
        raise ValueError("requested exact nbody route probe requires ARM64 native loop strip support")
    base = work / "emit"
    emitted = run([bender, "--no-jit", "--aot", source, "--native", "--no-auto-pgo", "-c", "-o", base],
                  ROOT, env, timeout=240)
    if emitted.returncode:
        raise ValueError(f"emitting native nbody C failed: {emitted.stderr[-1200:]!r}")
    code = work / "emit-native"
    roles = re.findall(r"^(\d+) advance$", (code / "native-executors.txt").read_text(), re.M)
    if len(roles) != 1:
        raise ValueError("expected one executor for advance")
    probe = work / "probe.c"
    probe.write_text(instrument((code/"native.c").read_text(), roles[0], is_stock))
    # Deliberate diagnostic relink (not the CLI's default link recipe).
    flags = ["-std=c99", "-O2", "-fno-fast-math", "-ffp-contract=off",
             "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NATIVE_TELEMETRY=0"]
    libs = ["-lm", "-ldl", "-lpthread"]
    if platform.system() == "Darwin":
        for framework in ("Metal", "Foundation", "MetalPerformanceShaders", "IOSurface"):
            libs.extend(["-framework", framework])
    result = []
    for mode, extra in (("probe-enabled", []), ("probe-disabled", ["-DBENDER_NATIVE_LOOP_STRIPS=0"])):
        exe = work / mode
        link = run([cc, *flags, *extra, *include, base.with_suffix(".c"), probe,
                    ROOT/"build/libbender.a", *libs, "-o", exe], ROOT, env, timeout=240)
        if link.returncode or not exe.is_file():
            raise ValueError(f"{mode} link failed: {link.stderr.decode(errors='replace')[-1600:]}")
        result.append((mode, [exe]))
    return result


def verify_routes(stderr, count, disabled, label):
    bins = [0]*13
    pair, drift = (9, 11) if disabled else (0, 6)
    bins[pair], bins[drift] = 10, 5
    values = " ".join(map(str, bins))
    want = "".join(f"advance-route {i} {values}\n" for i in range(count)).encode()
    if stderr != want:
        raise ValueError(f"{label}: generated route histogram drift: {stderr[:350]!r}")
