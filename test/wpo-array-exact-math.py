"""Linked differential for the six shared exact array math primitives.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Run from the repository root: python3 -B test/wpo-array-exact-math.py
Requires a native-executors CLI and matching headers/archive, and a C
compiler on AArch64 or x86-64 macOS/Linux. WPO_MACHINE_BUILD, BENDER_TOOLS,
CC and WPO_MACHINE_CLIBS select the build, generator tools and link command.
"""

import os
from pathlib import Path
import runpy
import shlex
import subprocess
import sys
import tempfile


MULTI_HARNESS = runpy.run_path(str(Path(__file__).with_name("wpo-array-multi.py")))
ROOT = MULTI_HARNESS["ROOT"]
MATH_MARKER = MULTI_HARNESS["MATH_MARKER"]
MULTI_MARKER = MULTI_HARNESS["MULTI_MARKER"]
PROBE = MULTI_HARNESS["PROBE"]
SUMMARY = MULTI_HARNESS["SUMMARY"]
FIXTURE = ROOT / "test/fixtures/wpo-array-exact-math.ben"
CALLER = "exact-array-math-caller"
LEAF = "exact-array-math"
COMMITS = ("positive-half", "negative-half", "positive-zero", "negative-zero",
           "round-to-zero", "large-integral")
REPLAYS = ("negative-sqrt", "dst-reader-alias", "audit-reader-alias")


def evidence(generated, enabled):
    native = (generated / "native.c").read_bytes()
    names = dict(line.split(" ", 1)[::-1]
                 for line in (generated / "native-executors.txt").read_text().splitlines())
    symbol = f"nx_{names[CALLER]}".encode()
    _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
    body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
    if not start or not end:
        raise RuntimeError(f"{generated.name}: missing boxed executor for {CALLER}")
    for marker in (MATH_MARKER, MULTI_MARKER, b"/* WPO shared array result */"):
        if native.count(marker) != int(enabled) or body.count(marker) != int(enabled):
            raise RuntimeError(f"{generated.name}/{CALLER}: unexpected {marker.decode()} count")
    if MULTI_HARNESS["CHECKED_MARKER"] in body:
        raise RuntimeError(f"{generated.name}/{CALLER}: expected binary64 writes")
    return names


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    tools = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
    cli = build / "bender"
    source = build.parent / "src"
    if not (source / "core/state.h").is_file():
        source = ROOT / "src"
    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = ["-lm", "-lpthread", "-ldl"]
    if sys.platform == "darwin":
        for framework in ("Metal", "Foundation", "MetalPerformanceShaders",
                          "MetalPerformanceShadersGraph", "IOSurface"):
            libs += ["-framework", framework]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", shlex.join(libs)))
    cache = work / "cache"
    cache.mkdir()
    env = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
    env.update(
        LC_ALL="C", XDG_CACHE_HOME=str(cache), TMPDIR=str(work),
        BENDER_TOOLS=str(tools), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_CODEGEN_SUPEROPS="1", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
        BENDER_SHARED_STACKS="0", BENDER_NATIVE_EXECUTORS="1", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
        BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
        BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
        BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
        BENDER_NATIVE_LOOP_STRIPS="0", BENDER_WPO_INCREMENTAL="0",
    )
    cflags = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
              "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_LOOP_STRIPS=0",
              "-I", build, "-I", source / "include", "-I", source / "conf")

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{shlex.join(map(str, argv))} exited {result.returncode}\n"
                               f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}")
        return result

    cases = COMMITS + REPLAYS
    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in cases}

    def check(image, label, enabled, **settings):
        for case in cases:
            actual = run(image, case, **settings)
            expected = oracle[case]
            stderr = SUMMARY.sub(b"", PROBE.sub(b"", actual.stderr))
            if (actual.stdout, stderr) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, stderr)!r}")
            want = [(b"length", b"1"), (b"write", b"1")] if enabled and case in COMMITS else []
            rows = PROBE.findall(actual.stderr)
            if sorted(rows) != want:
                raise RuntimeError(f"{label}/{case}: expected probes {want!r}, got {rows!r}")
        print(f"{label}: {len(cases)} cases matched VM; {len(COMMITS) if enabled else 0} committed",
              flush=True)

    # Exercise a locally bound function through real LDC and CALL1 slots.
    # Keep both versions under the same output and live replacement tests.
    # AI-authored by OpenAI GPT-6.3 Astra.
    alias = work / "aliased.ben"
    original = FIXTURE.read_text()
    call = "(put dst 1 (math/sqrt (in src 0)))"
    if original.count(call) != 1:
        raise RuntimeError("expected one direct square root to bind")
    alias.write_text(original.replace(call, "(def root math/sqrt)\n  (put dst 1 (root (in src 0)))"))
    for label, math, fixture in (("math-off", "0", FIXTURE), ("math-on", "1", FIXTURE),
                                 ("alias-off", "0", alias), ("alias-on", "1", alias)):
        enabled = math == "1"
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", fixture, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
            BENDER_WPO_PGO="1", BENDER_WPO_UNBOXED="1", BENDER_WPO_UNBOXED_LENGTH_I32="1",
            BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_ARRAY_MATH=math, BENDER_WPO_ARRAY_MULTI="1")
        names = evidence(generated, enabled)
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        check(image, label, enabled)
        if enabled:
            check(image, "forced-deopt", False, BENDER_NATIVE_FORCE_DEOPT="1")
            direct = work / (label + "-direct")
            run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
                f"-DEXACT_CALLER_CODE=nx_{names[CALLER]}_code",
                f"-DEXACT_LEAF_CODE=nx_{names[LEAF]}_code",
                ROOT / "test/c/wpo-array-exact-math.c", build / "libbender.a", *libs, "-o", direct)
            result = run(direct, f"(do\n{fixture.read_text()}\n[{CALLER} {LEAF}])")
            print(result.stdout.decode(), end="", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-array-exact-math-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
