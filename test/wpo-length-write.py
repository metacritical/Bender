"""AI-authored linked and direct differential for transactional array LEN calls.

From the repository root:
  python3 -B test/wpo-length-write.py

Requires a native-executors CLI and its matching headers/archive, and a C
compiler on AArch64 or x86-64 macOS/Linux. WPO_MACHINE_BUILD selects the build;
BENDER_TOOLS can select candidate tools. CC and WPO_MACHINE_CLIBS override linking.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-length-write.ben"
MARKER = b"/* WPO mixed SSA length write */"
DIRECT = {
    "bump-caller": "BUMP_CALLER", "bump-elements": "BUMP_LEAF",
    "prefix-caller": "PREFIX_CALLER", "write-prefix": "PREFIX_LEAF",
}
SUPPORTED = {"bump-caller", "prefix-caller"}
UNSUPPORTED = {"bit-caller"}
CASES = {"commit": 2, "limits": 2, "bounds": 0, "late-failure": 0, "alias": 0,
         "unsupported": 0}
FLAGS = {
    "BENDER_WPO_UNBOXED": "unboxed",
    "BENDER_WPO_UNBOXED_LENGTH": "length",
    "BENDER_WPO_UNBOXED_LENGTH_CFG": "cfg",
    "BENDER_WPO_UNBOXED_LENGTH_LOOP": "loop",
    "BENDER_WPO_UNBOXED_LENGTH_WRITE": "write",
}


def evidence(generated, enabled):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    for caller in sorted(SUPPORTED | UNSUPPORTED):
        if caller not in names:
            raise RuntimeError(f"{generated.name}: missing boxed executor for {caller}")
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated.name}: missing boxed executor body for {caller}")
        expected = int(enabled and caller in SUPPORTED)
        count = body.count(MARKER)
        if count != expected:
            raise RuntimeError(f"{generated.name}/{caller}: expected {expected} "
                               f"{MARKER.decode()} markers, found {count}")
    if native.count(MARKER) != (len(SUPPORTED) if enabled else 0):
        raise RuntimeError(f"{generated.name}: unexpected length write lowering outside named callers")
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
            raise RuntimeError(f"{argv[0]} exited {result.returncode}\n"
                               f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}")
        return result

    cflags = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
              "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_LOOP_STRIPS=0",
              "-I", build, "-I", source / "include", "-I", source / "conf")

    def generate(label, settings, enabled):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", image, **settings)
        names = evidence(generated, enabled)
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        return image, generated, names

    oracle = {case: run(cli, "--no-jit", FIXTURE, case) for case in CASES}

    def check(image, label, enabled, **settings):
        hits = {}
        for case, expected_hits in CASES.items():
            actual = run(image, case, **settings)
            program_err = re.sub(rb"^wpo-unboxed .*?\n", b"", actual.stderr, flags=re.M)
            expected = oracle[case]
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            want = [str(expected_hits).encode()] if enabled and expected_hits else []
            for counter in (b"length", b"write"):
                rows = re.findall(rb"^wpo-unboxed " + counter + rb"=([^\r\n]*)$", actual.stderr, re.M)
                if rows != want:
                    raise RuntimeError(f"{label}/{case}: expected {counter!r} probe {want!r}, got {rows!r}")
            if want:
                hits[case] = expected_hits
        print(f"{label}: {len(CASES)} cases matched VM; length hits {hits}")

    image, _, _ = generate("default", {}, False)
    check(image, "default", False)

    on = dict.fromkeys(FLAGS, "1")
    image, generated, names = generate("on", on, True)
    check(image, "on", True)
    check(image, "forced-deopt", False, BENDER_NATIVE_FORCE_DEOPT="1")
    barrier = work / "full-barrier"
    run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
        "-DBENDER_WPO_UNBOXED_PROBE", "-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1",
        image.with_suffix(".c"), generated / "native.c", build / "libbender.a", *libs, "-o", barrier)
    check(barrier, "full-barrier", False)
    run(*cc, *cflags, "-DBENDER_NATIVE_COMMIT_PROBE=1", "-c", generated / "native.c",
        "-o", work / "commit-probe.o")

    direct = work / "direct"
    symbols = [f"-D{tag}_CODE=nx_{names[name]}_code" for name, tag in DIRECT.items()]
    run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
        *symbols, ROOT / "test/c/wpo-length-write.c", build / "libbender.a", *libs, "-o", direct)
    result = run(direct, f"(do\n{FIXTURE.read_text()}\n)")
    print(result.stdout.decode(), end="")

    for flag, name in FLAGS.items():
        for value in (None, "0"):
            label = f"{name}-{'unset' if value is None else 'off'}"
            settings = {key: val for key, val in on.items() if key != flag}
            if value is not None:
                settings[flag] = value
            disabled, _, _ = generate(label, settings, False)
            check(disabled, label, False)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-length-write-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
