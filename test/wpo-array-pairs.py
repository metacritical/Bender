"""Compare emitted private array kernels and check actual entry and recovery.
ARM64 Clang and Python 3. AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
CLI = BUILD / "bender"
MARKER = "/* Paired private array iterations, ordered cell updates. */"


def helper(text, name):
    head = "static inline __attribute__((always_inline)) NXLS_STRICT_FP void "
    assert text.count(head + "nxls_parr_") == 1
    start = text.index(head + "nxls_parr_")
    stop = text.index("  *lp_ = polls_; }", start) + len("  *lp_ = polls_; }")
    return re.sub(r"nxls_parr_\d+_\d+(?:_paired)?", name, text[start:stop])


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work))
    for name in ("CALL_ABI", "GLOBAL_ARRAYS", "PRIVATE_UNROLL"):
        env["BENDER_WPO_" + name] = "1"

    def run(*args, **settings):
        result = subprocess.run(args, env={**env, **settings}, cwd=work,
                                capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
        if result.returncode:
            raise RuntimeError(args, result.returncode, result.stderr[-2400:])
        return result

    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-fno-math-errno", "-UNDEBUG", "-I", BUILD,
          "-I", ROOT / "src/include", "-I", ROOT / "src/conf", "-I", work]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))]
    normal = "-DBENDER_NATIVE_TELEMETRY=0"
    for source, cases in [(ROOT / "bench/benchmarksgame/nbody.ben", ("0", "1", "127", "1000")),
                          (ROOT / "test/fixtures/wpo-array-pairs.ben",
                           ("distinct", "alias", "nan", "nan-dst", "bad-scale", "coincident"))]:
        units = []
        for switch in ("0", "1"):
            target = work / (source.stem + switch)
            run(CLI, "--aot", source, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", target,
                BENDER_WPO_ARRAY_PAIRS=switch)
            path = Path(str(target) + "-native/native.c")
            text = path.read_text()
            assert text.count(MARKER) == int(switch), (source, switch)
            units.append(text)
        if source.stem == "nbody":
            original, candidate = helper(units[0], "original"), helper(units[1], "candidate")
            assert "polls_ += 205;" in candidate and candidate.count("vsqrtq_f64") == 5
            (work / "array-helpers.h").write_text(original + "\n" + candidate + "\n")
            probe = ROOT / "test/c/wpo-array-pairs.c"
            for flags in ([], ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]):
                run(*cc, normal, *flags, probe, "-lm", "-o", work / "probe")
                print(run(work / "probe").stdout.decode(), end="")
            run(*cc, normal, "-S", path, "-o", work / "generated.s")
            asm = (work / "generated.s").read_text()
            for op in ("fsqrt", "fdiv", "fmul", "fadd"):
                assert re.search(r"\b" + op + r"(\.2d|\s+v\d+\.2d)", asm)
            assert not re.search(r"\bf(n?m(add|sub)|ml[as])\b", asm)
        oracle = {n: run(CLI, "--no-jit", source, n, BENDER_NATIVE_EXECUTORS="0").stdout for n in cases}
        assert all(oracle.values())
        if "alias" in cases:
            assert all(b"<function pause>" in line for line in oracle.values())
            assert b"\\x7F\\xF8" in oracle["nan"] and b"\\x7F\\xF8" in oracle["nan-dst"]
            assert b"\ninf\n-inf\n" in oracle["coincident"]
            # Also link the unmodified scalar emitter. Both paths must recover
            # the same post-call frame, even after collection while suspended.
            base = work / (source.stem + "0")
            run(*cc, "-DBENDER_AOT_NATIVE_INIT", normal, Path(str(base) + "-native/native.c"),
                base.with_suffix(".c"), *libs, "-o", base)
            for n in cases:
                assert run(base, n).stdout == oracle[n], (n, "scalar emitter")
        path.write_text("""#include <stdio.h>
static unsigned hits;
static void __attribute__((destructor)) report(void) { fprintf(stderr, "pairs %u\\n", hits); }
""" + text.replace(MARKER, "++hits;"))
        for flags in ([normal], [normal, "-DBENDER_ARRAY_PAIRS_SCALAR"],
                      [normal, "-DBENDER_NATIVE_RETIRE_CENSUS=1"], ["-DBENDER_NATIVE_TELEMETRY=1"]):
            run(*cc, "-DBENDER_AOT_NATIVE_INIT", *flags, path, target.with_suffix(".c"), *libs, "-o", target)
            for n in cases:
                for settings in ([{}, dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0"),
                                  dict(BENDER_NATIVE_FORCE_DEOPT="1"), dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1")]
                                 if flags == [normal] else [{}]):
                    result = run(target, n, **settings)
                    assert result.stdout == oracle[n], (source, n, flags, settings)
                    hits = int(re.search(rb"pairs (\d+)", result.stderr)[1])
                    if (flags != [normal] or n in ("0", "alias", "nan", "nan-dst", "bad-scale")
                            or "BENDER_NATIVE_FORCE_DEOPT" in settings):
                        assert not hits, (n, hits, flags, settings)
                    elif not settings and n in ("1000", "distinct", "coincident"):
                        assert hits == (1000 if n == "1000" else 137), (n, flags, hits)
                        print(source.stem, n, hits, "paired helper calls")
        print("PASS", source.stem, "VM parity, scalar, telemetry, census, deopt, GC and no-refill modes")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="array-pairs-", dir=BUILD) as temp:
        check(Path(temp))
