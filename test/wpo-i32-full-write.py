"""Linked VM differential for general signed i32 full overwrites.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Run from the repository root: python3 -B test/wpo-i32-full-write.py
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
FIXTURE = ROOT / "test/fixtures/wpo-i32-full-write.ben"
MARKER = b"/* WPO i32 full overwrite */"
CHECKED = b"/* WPO checked i32 array write */"
I32_PROBE = re.compile(rb"^wpo-unboxed i32=([0-9]+)\r?\n", re.M)
PROBES = re.compile(
    rb"^wpo-unboxed (?:i32=[0-9]+|length=[0-9]+|write=[0-9]+|"
    rb"boxed=[0-9]+ strip=[0-9]+)\r?\n", re.M
)
SIGNED_FLAGS = {
    "BENDER_WPO_UNBOXED": "1",
    "BENDER_WPO_UNBOXED_LENGTH": "1",
    "BENDER_WPO_UNBOXED_LENGTH_CFG": "1",
    "BENDER_WPO_UNBOXED_LENGTH_LOOP": "1",
    "BENDER_WPO_UNBOXED_LENGTH_WRITE": "1",
    "BENDER_WPO_UNBOXED_LENGTH_I32": "1",
}
# Commits are expected with either enabled signed implementation.
CASES = {
    "zero": 1,
    "one": 1,
    "64": 1,
    "65": 1,
    "128": 1,
    "129": 0,
    "alias": 0,
    "late-invalid": 0,
    "post-loop-overflow": 0,
    "gc": 1,
    "signed-bounds": 1,
    "suffix": 1,
}


def evidence(generated, enabled):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    expected = int(enabled)
    markers = native.count(MARKER)
    if markers != expected:
        raise RuntimeError(f"{generated.name}: expected {expected} {MARKER.decode()} markers, "
                           f"found {markers}")
    for caller in ("full-write-caller", "suffix-write-caller"):
        if caller not in names:
            raise RuntimeError(f"{generated.name}: missing executor for {caller}")
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end or body.count(CHECKED) != 1:
            raise RuntimeError(f"{generated.name}/{caller}: missing checked signed call")
    if enabled:
        leaf = b"nx_wpo_unboxed_" + names["copy-and-adjust"].encode()
        _, start, helper = native.partition(b"static int " + leaf + b"(")
        helper, end, _ = helper.partition(b"\n}")
        if not start or not end or MARKER not in helper:
            raise RuntimeError(f"{generated.name}: full overwrite marker outside copy-and-adjust")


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

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in CASES}

    def generate(label, flag):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
            **SIGNED_FLAGS, BENDER_WPO_I32_FULL_WRITE=flag)
        evidence(generated, enabled=flag == "1")
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            build / "libbender.a", *libs, "-o", image)
        return image

    def check(image, label, *, forced=False):
        committed = 0
        for case, hits in CASES.items():
            expected = oracle[case]
            actual = run(image, case, BENDER_NATIVE_FORCE_DEOPT="1" if forced else "0")
            program_err = PROBES.sub(b"", actual.stderr)
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            want = [] if forced or not hits else [str(hits).encode()]
            got = I32_PROBE.findall(actual.stderr)
            if got != want:
                raise RuntimeError(f"{label}/{case}: expected i32 commits {want!r}, got {got!r}")
            committed += sum(map(int, got))
        print(f"{label}: {len(CASES)} cases matched VM; i32 commits={committed}", flush=True)

    check(generate("off", "0"), "off")
    enabled = generate("on", "1")
    check(enabled, "on")
    check(enabled, "forced-deopt", forced=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-i32-full-write-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
