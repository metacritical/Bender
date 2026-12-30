"""AI-authored linked and direct differential for checked i32 array writes.

Run from the repository root: python3 -B test/wpo-write-i32.py
Requires a native-executors CLI and its matching headers/archive on AArch64 or
x86-64 macOS/Linux. WPO_MACHINE_BUILD, BENDER_TOOLS, CC and WPO_MACHINE_CLIBS
select the runtime build, generator sources, compiler and linker flags.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-write-i32.ben"
CHECKED_MARKER = b"/* WPO checked i32 array write */"
WRITE_MARKER = b"/* WPO mixed SSA length write */"
CALLERS = ("checked-caller", "product-caller", "quotient-caller")
DIRECT = {"checked-caller": "CHECKED_CALLER", "write-checked": "CHECKED_LEAF"}
I32 = "BENDER_WPO_UNBOXED_LENGTH_I32"
PARENTS = ("BENDER_WPO_UNBOXED", "BENDER_WPO_UNBOXED_LENGTH",
           "BENDER_WPO_UNBOXED_LENGTH_CFG", "BENDER_WPO_UNBOXED_LENGTH_LOOP",
           "BENDER_WPO_UNBOXED_LENGTH_WRITE")
# Expected committed call in the legacy-double and checked-i32 builds.
# "double" is specifically the mul or div helper in either build.
CASES = {
    "phi": ("double", "i32"),
    "array-phi": ("double", "i32"),
    "bounds": ("double", "i32"),
    "bound-inputs": ("double", "i32"),
    "add-overflow": ("double", None),
    "sub-overflow": ("double", None),
    "add-immediate-overflow": ("double", None),
    "sub-immediate-overflow": ("double", None),
    "fraction": ("double", None),
    "fraction-arg": ("double", None),
    "zero": ("double", "i32"),
    "negative-zero": ("double", None),
    "negative-zero-arg": ("double", None),
    "subnormal": (None, None),
    "infinity": (None, None),
    "nan": (None, None),
    "range": ("double", None),
    "alias": (None, None),
    "mul": ("double", "double"),
    "div": ("double", "double"),
}
PROBE = re.compile(rb"^wpo-unboxed (length|write|i32)=(\d+)\r?\n", re.M)


def evidence(generated, mode, exact):
    native = (generated / "native.c").read_bytes()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    for caller in CALLERS:
        if caller not in names:
            raise RuntimeError(f"{generated.name}: no boxed executor for {caller}")
        symbol = b"nx_" + names[caller].encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated.name}: no boxed executor body for {caller}")
        checked = mode == "i32" and caller == "checked-caller"
        expectations = [(CHECKED_MARKER, int(checked))]
        preserves = checked and exact
        expectations.append((b"/* WPO exact i32 FP status */", int(preserves)))
        if mode:
            for marker in (b"fegetenv(&saved)", b"fesetenv(&saved)"):
                expectations.append((marker, int(not preserves)))
        if not checked:
            expectations.append((WRITE_MARKER, int(mode is not None)))
        for marker, expected in expectations:
            count = body.count(marker)
            if count != expected:
                raise RuntimeError(f"{generated.name}/{caller}: expected {expected} "
                                   f"{marker.decode()} markers, found {count}")
    if native.count(CHECKED_MARKER) != int(mode == "i32"):
        raise RuntimeError(f"{generated.name}: unexpected i32 lowering outside checked-caller")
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
    archive = build / "libbender.a"

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in CASES}

    def generate(label, settings, mode):
        image = work / label
        generated = work / f"{label}-native"
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", image, **settings)
        names = evidence(generated, mode, settings.get("BENDER_WPO_I32_EXACT") == "1")
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            "-DBENDER_WPO_UNBOXED_PROBE", image.with_suffix(".c"), generated / "native.c",
            archive, *libs, "-o", image)
        return image, generated, names

    def check(image, label, mode, **settings):
        committed = {"double": 0, "i32": 0}
        for case, (legacy, checked) in CASES.items():
            actual = run(image, case, **settings)
            expected = oracle[case]
            program_err = re.sub(rb"^wpo-unboxed .*?\n", b"", actual.stderr, flags=re.M)
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                                   f"got {(actual.stdout, program_err)!r}")
            hit = {"double": legacy, "i32": checked}.get(mode)
            want = [(b"length", b"1"), (b"write", b"1")] if hit else []
            if hit == "i32":
                want.append((b"i32", b"1"))
            rows = PROBE.findall(actual.stderr)
            if sorted(rows) != sorted(want):
                raise RuntimeError(f"{label}/{case}: expected probes {want!r}, got {rows!r}")
            if hit:
                committed[hit] += 1
        print(f"{label}: {len(CASES)} cases matched VM; commits {committed}", flush=True)

    parent_settings = dict.fromkeys(PARENTS, "1")
    enabled_settings = {**parent_settings, I32: "1"}
    variants = [("default", {}, None), ("i32-only", {I32: "1"}, None),
                ("legacy", parent_settings, "double"),
                ("i32-off", {**parent_settings, I32: "0"}, "double")]
    for parent in PARENTS:
        for disable in (None, "0"):
            settings = {flag: value for flag, value in enabled_settings.items() if flag != parent}
            if disable is not None:
                settings[parent] = disable
            label = parent.removeprefix("BENDER_WPO_UNBOXED").strip("_").lower() or "unboxed"
            variants.append((f"{label}-{disable or 'unset'}", settings, None))
    for label, settings, mode in variants:
        image, _, _ = generate(label, settings, mode)
        check(image, label, mode)

    for label, settings in (("checked", enabled_settings),
                            ("exact", {**enabled_settings, "BENDER_WPO_I32_EXACT": "1"}),
                            ("entry", {**enabled_settings, "BENDER_WPO_I32_ENTRY": "1"}),
                            ("both", {**enabled_settings, "BENDER_WPO_I32_ENTRY": "1",
                                      "BENDER_WPO_I32_EXACT": "1"})):
        image, generated, names = generate(label, settings, "i32")
        gated = "BENDER_WPO_I32_ENTRY" in settings
        if (generated / "native.c").read_bytes().count(b"bender_native_array_write_ok(f,") != int(gated):
            raise RuntimeError(f"{label}: wrong signed entry policy")
        check(image, label, "i32")
        check(image, label + "-forced-deopt", None, BENDER_NATIVE_FORCE_DEOPT="1")

        direct = work / "direct"
        symbols = [f"-D{tag}_CODE=nx_{names[name]}_code" for name, tag in DIRECT.items()]
        run(*cc, *cflags, "-std=c99", "-UNDEBUG", "-I", generated, "-I", source / "core",
            *(["-DWPO_TEST_ENTRY"] if gated else []),
            *symbols, ROOT / "test/c/wpo-write-i32.c", archive, *libs, "-o", direct)
        result = run(direct, f"(do\n{FIXTURE.read_text()}\n)")
        print(result.stdout.decode(), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-write-i32-", dir=ROOT.parent) as folder:
        qualify(Path(folder))
