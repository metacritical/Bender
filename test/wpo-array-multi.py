"""Linked VM differential for shared array math and multi-receiver writes.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Run from the repository root: python3 -B test/wpo-array-multi.py
Requires a native-executors CLI, its matching headers/archive, and a C
compiler on AArch64 or x86-64 macOS/Linux. WPO_MACHINE_BUILD, BENDER_TOOLS,
CC and WPO_MACHINE_CLIBS select the build, generator tools and link command.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-array-multi.ben"
READ = "array-multi-read-caller"
MULTI = "array-multi-overwrite-caller"
COMBINED = "array-multi-sqrt-caller"
COMBINED_LEAF = "array-multi-sqrt-overwrite"
MATH_MARKER = b"/* WPO shared exact math */"
MULTI_MARKER = b"/* WPO shared multiple writers */"
POOL_MARKER = b"/* WPO shared numeric pool */"
CHECKED_MARKER = b"/* WPO checked i32 array write */"
PROBE = re.compile(rb"^wpo-unboxed (length|write|i32)=([0-9]+)\n", re.M)
SUMMARY = re.compile(rb"^wpo-unboxed boxed=[0-9]+ strip=[0-9]+\n", re.M)
# Each successful case must commit at its own boxed call site.
CASES = {
    "read-commit": READ,
    "read-negative-zero": READ,
    "read-negative": None,
    "multi-commit": MULTI,
    "multi-alias": None,
    "combined-commit": COMBINED,
    "combined-growth": None,
    "combined-negative": None,
    "combined-alias": None,
}


def evidence(generated, active):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    for marker, sites in ((MATH_MARKER, {READ, COMBINED}), (MULTI_MARKER, {MULTI, COMBINED})):
        expected = len(sites & active)
        actual = native.count(marker)
        if actual != expected:
            raise RuntimeError(f"{generated.name}: expected {expected} {marker.decode()} markers, "
                               f"got {actual}")
    for caller in (READ, MULTI, COMBINED):
        if caller not in names:
            raise RuntimeError(f"{generated.name}: missing boxed executor for {caller}")
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated.name}/{caller}: missing boxed executor body")
        enabled = caller in active
        markers = {
            MATH_MARKER: int(enabled and caller in (READ, COMBINED)),
            MULTI_MARKER: int(enabled and caller in (MULTI, COMBINED)),
            CHECKED_MARKER: 0,
        }
        if caller == READ:
            markers[POOL_MARKER] = int(enabled)
        for marker, count in markers.items():
            actual = body.count(marker)
            if actual != count:
                raise RuntimeError(f"{generated.name}/{caller}: expected {count} {marker.decode()} "
                                   f"markers, got {actual}")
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
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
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

    def generate(label, active, global_arrays, math, multi):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
            BENDER_WPO_PGO="1", BENDER_WPO_UNBOXED="1", BENDER_WPO_UNBOXED_LENGTH_I32="1",
            BENDER_WPO_GLOBAL_ARRAYS=global_arrays, BENDER_WPO_ARRAY_MATH=math,
            BENDER_WPO_ARRAY_MULTI=multi)
        names = evidence(generated, active)
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        return image, generated, names

    def direct(generated, names):
        # Enter the generated CALL with a live frame so the harness can inspect
        # recovery before the VM replays it. AI-authored by OpenAI GPT-6.2 Sol Fast.
        image = work / "direct"
        run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
            f"-DCOMBINED_CALLER_CODE=nx_{names[COMBINED]}_code",
            f"-DCOMBINED_LEAF_CODE=nx_{names[COMBINED_LEAF]}_code",
            ROOT / "test/c/wpo-array-multi.c", build / "libbender.a", *libs, "-o", image)
        result = run(image, f"(do\n{FIXTURE.read_text()}\n[{COMBINED} {COMBINED_LEAF} math/abs])")
        print(result.stdout.decode(), end="", flush=True)

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in CASES}

    def check(image, label, active, **settings):
        hits = []
        for case, caller in CASES.items():
            actual = run(image, case, **settings)
            expected = oracle[case]
            program_err = SUMMARY.sub(b"", PROBE.sub(b"", actual.stderr))
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            want = []
            if caller in active:
                want.append((b"length", b"1"))
                if caller != READ:
                    want.append((b"write", b"1"))
                hits.append(case)
            rows = PROBE.findall(actual.stderr)
            if sorted(rows) != sorted(want):
                raise RuntimeError(f"{label}/{case}: expected probes {want!r}, got {rows!r}")
        print(f"{label}: {len(CASES)} cases matched VM; committed {', '.join(hits) or 'none'}",
              flush=True)

    for label, active, flags in (
        ("global-off", set(), ("0", "1", "1")),
        ("off", set(), ("1", "0", "0")),
        ("math-only", {READ}, ("1", "1", "0")),
        ("multi-only", {MULTI}, ("1", "0", "1")),
        ("both", {READ, MULTI, COMBINED}, ("1", "1", "1")),
    ):
        image, generated, names = generate(label, active, *flags)
        check(image, label, active)
        if label == "both":
            check(image, "forced-deopt", set(), BENDER_NATIVE_FORCE_DEOPT="1")
            direct(generated, names)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-array-multi-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
