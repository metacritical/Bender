"""Linked VM differential and direct final-poll replay for signed i32 full overwrites.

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
SHARED = b"/* WPO shared array storage */"
DIRTY = b"uint64_t dirty[2] ="
FINAL_POLL = b"if (!bender_native_poll_room_cached(cache, ticks)) return 0;"
DIRECT_CALLER = "immediate-write-caller"
DIRECT_LEAF = "copy-and-adjust-immediate"
I32_PROBE = re.compile(rb"^wpo-unboxed i32=([0-9]+)\r?\n", re.M)
FORWARD_PROBE = re.compile(rb"^wpo-unboxed forward=([0-9]+)\r?\n", re.M)
PROBES = re.compile(
    rb"^wpo-unboxed (?:i32=[0-9]+|forward=[0-9]+|length=[0-9]+|write=[0-9]+|"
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
# Commits are expected with either signed implementation; PUTI requires shared storage.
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
    "immediate": 1,
    "reverse": 1,
    "empty-range": 1,
    "upper-oob": 0,
}


def evidence(generated, enabled, shared, bounds, exact):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    expected = (2 + shared) if enabled else 0
    markers = native.count(MARKER)
    if markers != expected:
        raise RuntimeError(f"{generated.name}: expected {expected} {MARKER.decode()} markers, "
                           f"found {markers}")
    calls = {"full-write-caller": "copy-and-adjust", "suffix-write-caller": "copy-suffix-and-adjust"}
    calls["reverse-caller"] = "reverse-prefix"
    if shared:
        calls[DIRECT_CALLER] = DIRECT_LEAF
    for caller, leaf in calls.items():
        if caller not in names or leaf not in names:
            raise RuntimeError(f"{generated.name}: missing executor for {caller} or {leaf}")
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end or body.count(CHECKED) != 1:
            raise RuntimeError(f"{generated.name}/{caller}: missing checked signed call")
        for snapshot in (b"fegetenv(&saved)", b"fesetenv(&saved)"):
            if body.count(snapshot) != int(not exact):
                raise RuntimeError(f"{generated.name}/{caller}: wrong FP snapshot policy")
        if caller == DIRECT_CALLER and body.count(SHARED) != 1:
            raise RuntimeError(f"{generated.name}/{caller}: missing shared array call")

        symbol = b"nx_wpo_unboxed_" + names[leaf].encode()
        _, start, helper = native.partition(b"static int " + symbol + b"(")
        helper, end, _ = helper.partition(b"\n}")
        full = enabled and caller != "suffix-write-caller"
        expected_guards = (1 + (leaf == "reverse-prefix")) if bounds and full else 0
        if helper.count(b"/* WPO i32 induction bounds */") != expected_guards:
            raise RuntimeError(f"{generated.name}/{leaf}: expected {expected_guards} induction guards")
        if expected_guards == 2:
            inner = helper.rsplit(b"/* WPO i32 induction bounds */", 1)[1]
            if inner.count(b"original->count)) return 0;") != 1 or b"__builtin_" in inner:
                raise RuntimeError(f"{generated.name}/{leaf}: redundant bounds or overflow check")
        if not start or not end or helper.count(MARKER) != full or helper.count(DIRTY) != (not full):
            raise RuntimeError(f"{generated.name}/{leaf}: expected "
                               f"{'full overwrite' if full else 'dirty-mask staging'}")
        if leaf == DIRECT_LEAF and full:
            staging, poll, _ = helper.partition(FINAL_POLL)
            if not poll or not re.search(rb"\bcells\[1\] = ls_[0-9]+;", staging):
                raise RuntimeError(f"{generated.name}/{leaf}: missing PUTI staging before final poll")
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

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in CASES}

    archive = build / "libbender.a"

    def generate(label, *, enabled, shared, bounds=False, exact=False, entry=False, forward=False):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c", "-o", image,
            **SIGNED_FLAGS, BENDER_WPO_I32_FULL_WRITE=str(int(enabled)),
            BENDER_WPO_I32_BOUNDS=str(int(bounds)),
            BENDER_WPO_I32_EXACT=str(int(exact)),
            BENDER_WPO_I32_ENTRY=str(int(entry)),
            BENDER_WPO_I32_FORWARD=str(int(forward)),
            BENDER_WPO_PGO=str(int(shared)), BENDER_WPO_GLOBAL_ARRAYS=str(int(shared)))
        names = evidence(generated, enabled, shared, bounds, exact)
        native = (generated / "native.c").read_bytes()
        if native.count(b"/* WPO exact i32 FP status */") != (native.count(CHECKED) if exact else 0):
            raise RuntimeError(f"{label}: wrong FP rollback policy")
        forwarded = native.count(b"/* WPO forward signed PUSH2 */")
        if forwarded != (4 if forward else 0):
            raise RuntimeError(f"{label}: unexpected number of forwarded pairs: {forwarded}")
        if native.count(b"bender_native_array_write_ok(f,") != (native.count(CHECKED) if entry else 0) + forwarded:
            raise RuntimeError(f"{label}: wrong entry policy")
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            archive, *libs, "-o", image)
        return image, generated, names

    def check(image, label, *, shared, forced=False, forward=False):
        committed = 0
        for case, hits in CASES.items():
            expected = oracle[case]
            actual = run(image, case, BENDER_NATIVE_FORCE_DEOPT="1" if forced else "0")
            program_err = PROBES.sub(b"", actual.stderr)
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            if forced or (case == "immediate" and not shared):
                hits = 0
            want = [str(hits).encode()] if hits else []
            got = I32_PROBE.findall(actual.stderr)
            if got != want:
                raise RuntimeError(f"{label}/{case}: expected i32 commits {want!r}, got {got!r}")
            if FORWARD_PROBE.findall(actual.stderr) != (want if forward else []):
                raise RuntimeError(f"{label}/{case}: wrong forwarded commits: {actual.stderr!r}")
            committed += sum(map(int, got))
        print(f"{label}: {len(CASES)} cases matched VM; i32 commits={committed}", flush=True)

    def direct(generated, names, reverse=False, forward=False, ldc=False):
        image = work / "direct"
        parent, child = ("reverse-caller", "reverse-prefix") if reverse else (DIRECT_CALLER, DIRECT_LEAF)
        caller = f"nx_{names[parent]}_code"
        leaf = f"nx_{names[child]}_code"
        if ldc:
            run(cli, "--no-jit", ROOT / "test/wpo-forward-ldc.ben", generated / "forward-ldc.h",
                names[child], BENDER_WPO_I32_FORWARD="1", BENDER_WPO_I32_ENTRY="1",
                BENDER_WPO_I32_EXACT="1")
            caller = "nx_97001_code"
            parent = ("(asm {:arity 2 :constants [" + child + "] "
                      ":bytecode '[(push2 0 1) (ldc 1 0) (call 2 1) (ret 2)]})")
        run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
            *(["-DWPO_TEST_INDUCTION"] if reverse else []),
            *(["-DWPO_TEST_FORWARD"] if forward else []),
            *(["-DWPO_TEST_FORWARD_LDC"] if ldc else []),
            "-DWPO_TEST_FULL_WRITE", f"-DCHECKED_CALLER_CODE={caller}", f"-DCHECKED_LEAF_CODE={leaf}",
            ROOT / "test/c/wpo-write-i32.c", archive, *libs, "-o", image)
        result = run(image, f"(do\n{FIXTURE.read_text()}\n[{parent} {child}])")
        print(result.stdout.decode(), end="", flush=True)

    for shared in (False, True):
        prefix = "shared-" if shared else ""
        off, _, _ = generate(f"{prefix}off", enabled=False, shared=shared)
        check(off, f"{prefix}off", shared=shared)
        on, generated, names = generate(f"{prefix}on", enabled=True, shared=shared)
        check(on, f"{prefix}on", shared=shared)
        check(on, f"{prefix}forced-deopt", shared=shared, forced=True)
        if shared:
            direct(generated, names)
        bounded, generated, names = generate(f"{prefix}bounds", enabled=True, shared=shared, bounds=True)
        check(bounded, f"{prefix}bounds", shared=shared)
        check(bounded, f"{prefix}bounds-forced", shared=shared, forced=True)
        if shared:
            direct(generated, names)
            direct(generated, names, reverse=True)
            exact, generated, names = generate("shared-exact", enabled=True, shared=True,
                                               bounds=True, exact=True)
            check(exact, "shared-exact", shared=True)
            check(exact, "shared-exact-forced", shared=True, forced=True)
            direct(generated, names)
            direct(generated, names, reverse=True)
            entry, generated, names = generate("shared-entry", enabled=True, shared=True,
                                               bounds=True, exact=True, entry=True)
            check(entry, "shared-entry", shared=True)
            check(entry, "shared-entry-forced", shared=True, forced=True)
            direct(generated, names)
            direct(generated, names, reverse=True)
            forwarded, generated, names = generate("shared-forward", enabled=True, shared=True,
                                                    bounds=True, exact=True, entry=True, forward=True)
            check(forwarded, "shared-forward", shared=True, forward=True)
            check(forwarded, "shared-forward-forced", shared=True, forced=True, forward=True)
            for reverse in (False, True):
                direct(generated, names, reverse=reverse, forward=True)
                direct(generated, names, reverse=reverse, forward=True, ldc=True)
                direct(generated, names, reverse=reverse)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-i32-full-write-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
