"""Replay both lanes at a real generated call, and compare suspended VM slots.
AI-authored by OpenAI GPT-6.3 Astra. ARM64 Clang; make test-wpo-countdown-pairs.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
CLI = BUILD / "bender"
SOURCE = ROOT / "test/fixtures/wpo-countdown-pairs.ben"
MARKER = "/* Independent countdown pair, exact scalar tail. */"
COUNTERS = r"""
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
static unsigned paired, used, diverged, scalar;
static int expected_second;
static void __attribute__((destructor)) report_pairs(void) {
    fprintf(stderr, "counts %u %u %u %u\n", paired, used, diverged, scalar);
}
"""


def instrument(code):
    # The fixture seeds only locals. Save the two input vectors before
    # the body can overwrite them. Compare exception flags in isolation.
    before, paired = code.split(MARKER)
    region, after = paired.split("nxls_sp_ = nxls_lp_;", 1)
    helper = re.search(r"= (nxls_pfn_\w+)\(", region)[1]
    consume = re.search(r"nxls_lp_ = 1 \+ nxls_pending_\d+;", region)[0]
    first = "nxls_lp_ = 1 + a;"
    assert region.count(first) == region.count("int a = limit, b = limit;") == 1
    region = region.replace(consume, consume + """
        if (++used != paired || nxls_lp_ != expected_second) abort();""")
    region = region.replace("int a = limit, b = limit;", """
        fenv_t saved;
        if (feholdexcept(&saved)) abort();
        PairD x = v0_, y = v1_;
        int a = limit, b = limit;""")
    region = region.replace(first, first + """
        int flags = fetestexcept(FE_ALL_EXCEPT);
        if (feclearexcept(FE_ALL_EXCEPT)) abort();
        int32_t p, q;
        double left = HELPER(x[0], y[0], pair_limit_d_, &p);
        double right = HELPER(x[1], y[1], pair_limit_d_, &q);
        if (flags != fetestexcept(FE_ALL_EXCEPT) || a != left || b != right ||
            nxls_lp_ != p || q != b + 1 || paired != used) abort();
        if (feupdateenv(&saved)) abort();
        expected_second = q;
        ++paired;
        diverged += a != b;
    """.replace("HELPER", helper))
    region = region.replace("= " + helper + "(nxls_", "= (++scalar, " + helper + ")(nxls_")
    return COUNTERS + before + MARKER + region + "nxls_sp_ = nxls_lp_;" + after


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work))
    for name in ("PRIVATE_COUNTDOWN", "PRIVATE_SQUARES", "PRIVATE_DOUBLE", "CALL_ABI", "GLOBAL_ARRAYS"):
        env["BENDER_WPO_" + name] = "1"

    def run(*args, **settings):
        result = subprocess.run(args, env={**env, **settings}, cwd=work,
                                capture_output=True, stdin=subprocess.DEVNULL, timeout=90)
        if result.returncode:
            raise RuntimeError(args, result.returncode, result.stderr[-2000:])
        return result

    for switch in ("0", "1"):
        base = work / ("probe" + switch)
        run(CLI, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", base,
            BENDER_WPO_PRIVATE_PAIRS=switch)
        path = Path(str(base) + "-native/native.c")
        code = path.read_text()
        assert code.count(MARKER) == int(switch) and "nxls_pfn_" in code

    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT", "-I", BUILD,
          "-I", ROOT / "src/include", "-I", ROOT / "src/conf"]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))
    run(*cc, "-DBENDER_NATIVE_TELEMETRY=0", "-S", path, "-o", work / "probe.s")
    asm = (work / "probe.s").read_text()
    assert re.search(r"\bfmul(\.2d|\s+v\d+\.2d)", asm)
    assert not re.search(r"\bf(n?m(add|sub)|ml[as])\b", asm)
    path.write_text(instrument(code))
    oracle = {n: run(CLI, "--no-jit", SOURCE, n).stdout for n in ("-1", "0", "1", "2.5", "50", "256", "257")}
    assert all(out.count(b"buffer/push-byte") == 144 for out in oracle.values())
    for flags in (["-DBENDER_NATIVE_TELEMETRY=0"], ["-DBENDER_NATIVE_TELEMETRY=1"],
                  ["-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_RETIRE_CENSUS=1"]):
        run(*cc, *flags, path, base.with_suffix(".c"), BUILD / "libbender.a", *libs, "-o", base)
        for n in oracle if flags == ["-DBENDER_NATIVE_TELEMETRY=0"] else ["50"]:
            modes = [{}]
            if n == "50" and flags == ["-DBENDER_NATIVE_TELEMETRY=0"]:
                modes += [dict(BENDER_NATIVE_FORCE_DEOPT="1"), dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1"),
                          dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0")]
            for mode in modes:
                result = run(base, n, **mode)
                assert result.stdout == oracle[n], (n, mode, flags)
                counts = re.search(rb"counts (\d+) (\d+) (\d+) (\d+)", result.stderr)
                pairs, used, diff, scalar = map(int, counts.groups())
                assert pairs == used, (mode, result.stderr)
                if flags != ["-DBENDER_NATIVE_TELEMETRY=0"] or n in ("-1", "2.5", "257") or "BENDER_NATIVE_FORCE_DEOPT" in mode:
                    assert pairs == 0
                elif not mode:
                    assert pairs and scalar and (diff or n == "0"), (n, result.stderr)
                    print(f"limit {n}: {pairs} pairs, {diff} divergent, {scalar} scalar calls")
    print("countdown pairs: scalar replay, polls, FP flags, growth, suspended slots and guards passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="countdown-pairs-") as tmp:
        check(Path(tmp))
