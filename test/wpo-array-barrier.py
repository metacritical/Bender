"""AI-authored regression for AOT array stores linked to a full-barrier runtime.

Run python3 -B test/wpo-array-barrier.py from a native-executors checkout
with build/bender, build/libbender.a, and build/c/bender.c already built.
Requires AArch64 or x86-64 macOS/Linux. WPO_MACHINE_BUILD selects the build
directory; CC and WPO_MACHINE_CLIBS select the compiler and link libraries.
"""

import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SITES = {
    "prefix-caller": ("WRITE_CALLER", "/* WPO mixed SSA length write */"),
    "write-prefix": ("WRITE_LEAF", None),
    "bump-caller": ("I32_CALLER", "/* WPO checked i32 array write */"),
    "bump-elements": ("I32_LEAF", None),
    "copy-call": ("TRANSFER", "/* WPO array transfer */"),
}
EXPECTED = {
    "default": {"write": (0, 0, 1), "i32": (0, 0, 1), "transfer": (0, 0, 3)},
    "full-barrier": {"write": (2, 2, 0), "i32": (2, 2, 0), "transfer": (3, 3, 0)},
}


def site_defines(generated):
    names = {name: ident for ident, name in (
        line.split(" ", 1) for line in
        (generated / "native-executors.txt").read_text().splitlines()
    )}
    native = (generated / "native.c").read_text()
    defines = []
    for name, (macro, marker) in SITES.items():
        ident = names.get(name, "")
        if not ident.isdecimal():
            raise RuntimeError(f"missing boxed executor ID for {name}")
        symbol = "nx_" + ident
        _, start, body = native.partition(f"static BenderNativeStep {symbol}(")
        body, end, _ = body.partition(f"static const BenderNativeCode {symbol}_code =")
        if not start or not end or (marker and body.count(marker) != 1):
            raise RuntimeError(f"missing expected executor or fast path for {name}")
        defines.append(f"-D{macro}_CODE={symbol}_code")
    return defines


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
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
        BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_CODEGEN_SUPEROPS="1", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
        BENDER_SHARED_STACKS="0", BENDER_NATIVE_EXECUTORS="1", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
        BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
        BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
        BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
        BENDER_NATIVE_LOOP_STRIPS="0", BENDER_WPO_INCREMENTAL="0",
        BENDER_WPO_UNBOXED="1", BENDER_WPO_UNBOXED_LENGTH="1",
        BENDER_WPO_UNBOXED_LENGTH_CFG="1", BENDER_WPO_UNBOXED_LENGTH_LOOP="1",
        BENDER_WPO_UNBOXED_LENGTH_WRITE="1", BENDER_WPO_ARRAY_TRANSFER="1",
        BENDER_WPO_UNBOXED_LENGTH_I32="1",
    )

    def run(*argv):
        result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, text=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{shlex.join(map(str, argv))}: exit {result.returncode}\n"
                               f"{result.stdout[-4000:]}{result.stderr[-6000:]}")
        return result.stdout

    # All cases use the tracked fixtures and the same generated translation
    # unit in both links. Only the alternate runtime is compiled with the
    # full-barrier define.
    fixtures = ROOT / "test/fixtures"
    source = "\n".join((fixtures / name).read_text() for name in
                       ("wpo-length-write.ben", "wpo-array-transfer.ben"))
    fixture = work / "fixture.ben"
    fixture.write_text(f"(do\n{source}\n[prefix-caller write-prefix copy-call bump-caller bump-elements])\n")
    run(build / "bender", "--aot", fixture, "--native", "--no-auto-pgo", "--no-jit",
        "-c", "-o", work / "fixture")
    generated = work / "fixture-native"
    defines = site_defines(generated)
    includes = ["-I", ROOT / "src/include", "-I", ROOT / "src/conf", "-I", build]
    cflags = ["-std=c99", "-w", "-ffp-contract=off", *includes]
    runtime = work / "full-barrier.o"
    run(*cc, *cflags, "-O0", "-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1",
        "-c", build / "c/bender.c", "-o", runtime)
    harness = work / "harness.o"
    run(*cc, *cflags, "-O2", "-UNDEBUG", "-DBENDER_NATIVE_TELEMETRY=0",
        "-DBENDER_NATIVE_LOOP_STRIPS=0", "-I", generated, *defines,
        "-c", ROOT / "test/c/wpo-array-barrier.c", "-o", harness)

    failures = []
    for label, library in (("default", build / "libbender.a"), ("full-barrier", runtime)):
        image = work / label
        run(*cc, harness, library, *libs, "-o", image)
        actual = {}
        for line in run(image, fixture).splitlines():
            case, *counts = line.split()
            if case in actual:
                raise RuntimeError(f"{label}: duplicate result for {case}")
            actual[case] = tuple(map(int, counts))
        if actual.keys() != EXPECTED[label].keys():
            raise RuntimeError(f"{label}: unexpected cases {actual}")
        for case, expected in EXPECTED[label].items():
            print(f"{label}/{case}: VM barriers, AOT barriers, commit probe = {actual[case]}")
            if actual[case] != expected:
                failures.append(f"{label}/{case}: expected {expected}, got {actual[case]}")
    if failures:
        raise SystemExit("\n".join(failures))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-array-barrier-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
