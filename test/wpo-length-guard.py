"""AI-authored direct test of AOT boxed mixed-length CALL and CALL1.

Run with python3 -B test/wpo-length-guard.py on macOS or Linux with an
AArch64 or x86-64 native-executors build and a C compiler. WPO_MACHINE_BUILD
selects the matching CLI, headers and archive. CC and WPO_MACHINE_CLIBS
override the C compiler and runtime libraries. BENDER_TOOLS selects the
AOT source tree.
"""

import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-length-guard.ben"


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    tools = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
    cache = work / "cache"
    cache.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(
        LC_ALL="C", XDG_CACHE_HOME=str(cache), TMPDIR=str(work),
        BENDER_TOOLS=str(tools), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_CODEGEN_SUPEROPS="1", BENDER_TIMESLICE="0", BENDER_SHARED_STACKS="0",
        BENDER_NATIVE_EXECUTORS="1", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
        BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
        BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
        BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
        BENDER_WPO_INCREMENTAL="0", BENDER_WPO_UNBOXED="1",
        BENDER_WPO_UNBOXED_LENGTH="1", BENDER_WPO_UNBOXED_LENGTH_CFG="1",
    )

    def run(*argv):
        result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, text=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{argv[0]} exited {result.returncode}\n"
                               f"{result.stdout[-4000:]}\n{result.stderr[-6000:]}")
        return result.stdout

    run(build / "bender", "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit",
        "-c", "-o", "guard")
    generated = work / "guard-native"
    names = {name: ident for ident, name in
             (row.split(" ", 1) for row in
              (generated / "native-executors.txt").read_text().splitlines())}
    native = (generated / "native.c").read_text()
    symbols = {}
    for name, tag, cfg in (("length-call", "CALL", True), ("length-call1", "CALL1", False)):
        symbol = f"nx_{names[name]}"
        _, start, body = native.partition(f"static BenderNativeStep {symbol}(")
        body, end, _ = body.partition(f"static const BenderNativeCode {symbol}_code =")
        if (not start or not end or body.count("/* WPO guarded array length call */") != 1
                or ("/* WPO mixed SSA length CFG */" in body) != cfg):
            raise RuntimeError(f"{name}: missing expected boxed mixed-length lowering")
        symbols[f"{tag}_CODE"] = symbol + "_code"
        symbols[f"{tag}_RETIRED"] = symbol + "_retired"
    for name, tag in (("length-mixed", "MIXED"), ("length-unary", "UNARY"),
                      ("other-mixed", "OTHER_MIXED"), ("other-unary", "OTHER_UNARY")):
        symbols[f"{tag}_CODE"] = f"nx_{names[name]}_code"

    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = ["-lm", "-lpthread", "-ldl"]
    if sys.platform == "darwin":
        for framework in ("Metal", "Foundation", "MetalPerformanceShaders",
                          "MetalPerformanceShadersGraph", "IOSurface"):
            libs += ["-framework", framework]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", shlex.join(libs)))
    image = work / "length-guard"
    source = build.parent / "src"
    if not (source / "core/state.h").is_file():
        # The Rosetta runner builds this checkout's amalgamation in scratch.
        source = ROOT / "src"
    run(*cc, "-std=c99", "-O3", "-fwrapv", "-fno-fast-math", "-ffp-contract=off",
        "-UNDEBUG", "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_LOOP_STRIPS=0",
        "-I", generated, "-I", build, "-I", source / "include",
        "-I", source / "conf", "-I", source / "core",
        *(f"-D{tag}={symbol}" for tag, symbol in symbols.items()),
        ROOT / "test/c/wpo-length-guard.c", build / "libbender.a", *libs, "-o", image)
    # The AOT analysis compiles a single `do`; compiling the forms separately
    # here would turn captured upvalues into top-level constant loads.
    print(run(image, f"(do\n{FIXTURE.read_text()}\n)"), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-length-guard-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
