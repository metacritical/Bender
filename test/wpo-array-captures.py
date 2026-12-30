"""Linked VM differential for binary64 array writes with live numeric captures.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Run from the repository root: python3 -B test/wpo-array-captures.py
Requires a native-executors CLI, matching headers/archive, and a C compiler on
AArch64 or x86-64 macOS/Linux. WPO_MACHINE_BUILD, BENDER_TOOLS, CC and
WPO_MACHINE_CLIBS select the build, generator tools and link command.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-array-captures.ben"
CALLER = "capture-array-caller"
LEAF = "capture-array-change"
MARKER = b"/* WPO shared numeric captures */"
CHECKED_MARKER = b"/* WPO checked i32 array write */"
PROBE = re.compile(rb"^wpo-unboxed (length|write|i32)=([0-9]+)\n", re.M)
SUMMARY = re.compile(rb"^wpo-unboxed boxed=[0-9]+ strip=[0-9]+\n", re.M)
CASES = {"commit": True, "signed-zero": True, "same-index": True, "growth": False}
PREREQUISITES = dict(BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_UNBOXED="1", BENDER_WPO_PGO="1")


def evidence(generated, enabled):
    native = (generated / "native.c").read_bytes()
    count = native.count(MARKER)
    if count != int(enabled):
        raise RuntimeError(f"{generated.name}: expected {int(enabled)} capture call markers, got {count}")
    if not enabled:
        return None

    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    for name in (CALLER, LEAF):
        if name not in names:
            raise RuntimeError(f"{generated.name}: missing executor for {name}")
    symbol = f"nx_{names[CALLER]}".encode()
    _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
    body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
    if not start or not end or body.count(MARKER) != 1 or CHECKED_MARKER in body:
        raise RuntimeError(f"{generated.name}: missing binary64 capture call in {CALLER}")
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
        BENDER_WPO_UNBOXED_LENGTH_I32="0",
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

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0") for case in CASES}

    def check(image, label, enabled, **settings):
        for case, commits in CASES.items():
            actual = run(image, case, **settings)
            expected = oracle[case]
            program_err = SUMMARY.sub(b"", PROBE.sub(b"", actual.stderr))
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            want = [(b"length", b"1"), (b"write", b"1")] if enabled and commits else []
            rows = sorted(PROBE.findall(actual.stderr))
            if rows != want:
                raise RuntimeError(f"{label}/{case}: expected probes {want!r}, got {rows!r}")
        print(f"{label}: {len(CASES)} cases matched VM; {sum(CASES.values()) if enabled else 0} commits",
              flush=True)

    for label, settings, enabled in (
        ("default-off", {}, False),
        ("captures-off", dict(BENDER_WPO_ARRAY_CAPTURES="0"), False),
        ("captures-on", dict(BENDER_WPO_ARRAY_CAPTURES="1"), True),
        ("global-arrays-off", dict(BENDER_WPO_ARRAY_CAPTURES="1", BENDER_WPO_GLOBAL_ARRAYS="0"), False),
        ("unboxed-off", dict(BENDER_WPO_ARRAY_CAPTURES="1", BENDER_WPO_UNBOXED="0"), False),
        ("pgo-off", dict(BENDER_WPO_ARRAY_CAPTURES="1", BENDER_WPO_PGO="0"), False),
    ):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
            **{**PREREQUISITES, **settings})
        names = evidence(generated, enabled)
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        check(image, label, enabled)
        if enabled:
            check(image, "forced-deopt", False, BENDER_NATIVE_FORCE_DEOPT="1")
            direct = work / "direct"
            run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
                f"-DCAPTURE_CALLER_CODE=nx_{names[CALLER]}_code",
                f"-DCAPTURE_LEAF_CODE=nx_{names[LEAF]}_code",
                ROOT / "test/c/wpo-array-captures.c", build / "libbender.a", *libs, "-o", direct)
            replacement = """(fn [a i j]
              (put a i (- capture-array-scale (in a i)))
              (put a j (- capture-array-offset (in a i)))
              a)"""
            result = run(direct, f"(do\n{FIXTURE.read_text()}\n[{CALLER} {LEAF} {replacement}])")
            print(result.stdout.decode(), end="", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-array-captures-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
