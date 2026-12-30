"""Linked VM differential for shared array storage, receiver results and numeric pools.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Run from the repository root: python3 -B test/wpo-shared-arrays.py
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
FIXTURE = ROOT / "test/fixtures/wpo-shared-arrays.ben"
CALLER = "shared-array-caller"
FORWARDED_CALLER = "shared-array-forwarded-caller"
FORWARDED_LEAF = "shared-array-forwarded-update"
DIRECT = {"shared-read-caller": "READ_CALLER", "shared-array-read": "READ_LEAF"}
ACYCLIC_CALLERS = ("shared-immediate-read-caller", "shared-immediate-update-caller",
                   "shared-array-result-caller")
POOL_CALLERS = ("shared-array-pool-caller", "shared-array-integral-pool-caller")
POOL_MARKER = b"/* WPO shared numeric pool */"
CHECKED_MARKER = b"/* WPO checked i32 array write */"
MARKERS = {
    b"/* WPO shared array storage */": 8,
    b"/* WPO mixed SSA length loop */": 4,
    b"/* WPO shared array acyclic */": 4,
    b"/* WPO shared array result */": 1,
    POOL_MARKER: 2,
}
GLOBAL_ARRAYS = "BENDER_WPO_GLOBAL_ARRAYS"
I32 = "BENDER_WPO_UNBOXED_LENGTH_I32"
# Commit widths for the double and checked-i32 builds. Even an integer-valued
# LDC stays binary64.
# AI-authored by OpenAI GPT-6.2 Sol Fast.
CASES = {
    "commit": ("binary64", "i32"),
    "growth": (None, None),
    "nonnumeric": (None, None),
    "i32-overflow": ("binary64", None),
    "f64-overflow": (None, None),
    "negative-zero": ("binary64", None),
    "forwarded-commit": ("binary64", "i32"),
    "forwarded-replay": (None, None),
    "immediate-commit": ("binary64", "i32"),
    "immediate-growth": (None, None),
    "result-commit": ("binary64", "i32"),
    "result-fractional": ("binary64", None),
    "result-growth": (None, None),
    "result-alias": (None, None),
    "pool-commit": ("binary64", "binary64"),
    "pool-growth": (None, None),
    "pool-integral-commit": ("binary64", "binary64"),
}
READS = {
    "read": b"15\n",
    "read-limit": b"256\n",
    "read-replay": b"258\n",
    "immediate-read": b"13\n",
}
PROBE = re.compile(rb"^wpo-unboxed (length|write|i32)=([^\r\n]*)$", re.M)
SUMMARY = re.compile(rb"^wpo-unboxed boxed=[0-9]+ strip=[0-9]+\n", re.M)


def program_stderr(stderr):
    # The instrumented runtime also prints its aggregate dispatch counts.
    # Keep every unrelated diagnostic. AI-authored by OpenAI GPT-6.3 Astra.
    return SUMMARY.sub(b"", re.sub(rb"^wpo-unboxed (?:length|write|i32)=[0-9]+\n", b"", stderr, flags=re.M))


def evidence(generated, enabled, checked):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    required = (CALLER, FORWARDED_CALLER, *ACYCLIC_CALLERS, *POOL_CALLERS)
    if enabled:
        required += (FORWARDED_LEAF, *DIRECT)
    for name in required:
        if name not in names:
            raise RuntimeError(f"{generated.name}: missing boxed executor for {name}")
    for marker, count in MARKERS.items():
        expected = count if enabled else 0
        actual = native.count(marker)
        if actual != expected:
            raise RuntimeError(f"{generated.name}: expected {expected} {marker.decode()} markers, "
                               f"got {actual}")
    for caller in POOL_CALLERS:
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated.name}/{caller}: missing boxed executor body")
        count = body.count(POOL_MARKER)
        if count != int(enabled) or CHECKED_MARKER in body:
            raise RuntimeError(f"{generated.name}/{caller}: expected {int(enabled)} pool markers "
                               f"and no i32 marker; got {count} pool markers and "
                               f"{body.count(CHECKED_MARKER)} i32 markers")
    if enabled:
        symbol = f"nx_wpo_unboxed_{names[FORWARDED_LEAF]}".encode()
        _, declaration, body = native.partition(b"static int " + symbol + b"(")
        body, close, _ = body.partition(b"\n}\n")
        origin = b"original" if checked else b"&shadow"
        guard = rb"if \(ls_[1-9][0-9]* != " + origin + rb"\) return 0;"
        if not declaration or not close or not re.search(guard, body):
            raise RuntimeError(f"{generated.name}: missing forwarded PUT origin guard")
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

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{shlex.join(map(str, argv))} exited {result.returncode}\n"
                               f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}")
        return result

    cflags = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
              "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_LOOP_STRIPS=0",
              "-I", build, "-I", source / "include", "-I", source / "conf")
    wpo = {"BENDER_WPO_PGO": "1", "BENDER_WPO_UNBOXED": "1"}

    def generate(label, settings):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", image, **{**wpo, **settings})
        names = evidence(generated, settings[GLOBAL_ARRAYS] == "1", settings.get(I32) == "1")
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        return image, generated, names

    def direct(generated, names):
        image = work / "direct"
        symbols = [f"-D{tag}_CODE=nx_{names[name]}_code" for name, tag in DIRECT.items()]
        run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
            *symbols, ROOT / "test/c/wpo-shared-arrays.c", build / "libbender.a",
            *libs, "-o", image)
        result = run(image, f"(do\n{FIXTURE.read_text()}\n[{' '.join(DIRECT)}])")
        print(result.stdout.decode(), end="", flush=True)

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in (*CASES, *READS)}

    def check(image, label, mode=None, **settings):
        hits = {}
        for case, result in READS.items():
            actual = run(image, case, **settings)
            assert actual.stdout == oracle[case].stdout == result, (label, case, actual.stdout)
            expected = [(b"length", b"1")] if mode is not None and case != "read-replay" else []
            assert PROBE.findall(actual.stderr) == expected, (label, case, actual.stderr)
            assert program_stderr(actual.stderr) == oracle[case].stderr, (label, case, actual.stderr)
        for case, widths in CASES.items():
            actual = run(image, case, **settings)
            expected = oracle[case]
            program_err = program_stderr(actual.stderr)
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            width = widths[mode] if mode is not None else None
            want = [(b"write", b"1"), (b"length", b"1")] if width else []
            if width == "i32":
                want.append((b"i32", b"1"))
            rows = PROBE.findall(actual.stderr)
            if sorted(rows) != sorted(want):
                raise RuntimeError(f"{label}/{case}: expected probes {want!r}, got {rows!r}")
            if width:
                hits[case] = width
        print(f"{label}: {len(CASES) + len(READS)} cases matched VM; write hits {hits}", flush=True)

    image, _, _ = generate("off", {GLOBAL_ARRAYS: "0", I32: "1"})
    check(image, "off")
    image, _, _ = generate("double", {GLOBAL_ARRAYS: "1"})
    check(image, "double", 0)
    image, generated, names = generate("i32", {GLOBAL_ARRAYS: "1", I32: "1"})
    check(image, "i32", 1)
    check(image, "forced-deopt", BENDER_NATIVE_FORCE_DEOPT="1")
    direct(generated, names)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-shared-arrays-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
