"""AI-authored linked differential for WPO ordinary array read reuse.

Run `python3 -B test/wpo-array-reuse.py` with an AArch64 binary64 NaN-boxing
native-executors build with ev support and Clang or GCC. CC, BENDER_TOOLS and
WPO_ARRAY_REUSE_BUILD can select the compiler, AOT tools and runtime build.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_ARRAY_REUSE_BUILD", ROOT / "build")).absolute()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).absolute()
FIXTURE = ROOT / "test/fixtures/wpo-array-reuse.ben"
FP_TEST = ROOT / "test/c/wpo-array-reuse-fp.c"
MARKER = "/* array read reuse */"
REUSED = re.compile(r"^array-reuse: reused=(\d+)$", re.MULTILINE)
CASES = ("disjoint", "alias-dst", "alias-out", "tuple", "index", "fallback", "scheduled")
FRAMEWORKS = ("Metal", "Foundation", "MetalPerformanceShaders",
              "MetalPerformanceShadersGraph", "IOSurface")


def check(work):
    (work / "tmp").mkdir()
    (work / "cache").mkdir()
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(LC_ALL="C", TMPDIR=str(work / "tmp"), XDG_CACHE_HOME=str(work / "cache"),
               BENDER_TOOLS=str(TOOLS), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               BENDER_NATIVE_EXECUTORS="1", BENDER_NATIVE_LOOP_STRIP="1",
               BENDER_NATIVE_LOOP_STRIP_ARRAYS="1", BENDER_NATIVE_LOOP_STRIP_LOG="1",
               BENDER_TIMESLICE="0", BENDER_SCHED_FAIRTICK="0", BENDER_QUANTUM_REFILL="0",
               BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings},
                                stdin=subprocess.DEVNULL, capture_output=True,
                                text=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{argv} exited {result.returncode}\n"
                               f"{result.stdout}\n{result.stderr}")
        assert "registration refused" not in result.stderr, result.stderr
        return result.stdout, result.stderr

    compiler = BUILD / "bender"
    oracle = {case: run(compiler, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")[0]
              for case in CASES}
    assert '8000000000000000"]' in oracle["disjoint"], oracle["disjoint"]
    assert 'fff0000000000000"]' in oracle["disjoint"], oracle["disjoint"]
    assert oracle["alias-dst"].splitlines()[-1].startswith('@["3fc5555555555555"')
    assert oracle["alias-out"].splitlines()[-1].startswith('@["3fb999999999999a"')
    assert oracle["tuple"] == oracle["disjoint"]
    assert oracle["index"] == "28 @[6 8 12]\n", oracle["index"]
    assert oracle["fallback"].splitlines()[0] == "4 @[6 8 12 20] @[0.5 0.25 0.125 0.0625]"
    assert oracle["fallback"].splitlines()[1].endswith(
        'method :+ for :bad") @[6 8 -1 -1] @[0.5 0.25 -1 -1]')
    assert oracle["scheduled"] == "@[:start :collected :finish] 6001 12 0.125\n"

    cc = shlex.split(os.environ.get("CC", "cc"))
    cc += ["-std=c99", "-O2", "-fno-fast-math", "-ffp-contract=off", "-UNDEBUG",
           "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-I", BUILD, "-I", ROOT / "src/include",
           "-iquote", ROOT / "src/core", "-I", ROOT / "src/conf"]
    libs = [BUILD / "libbender.a", "-lm", "-ldl", "-lpthread"]
    if sys.platform == "darwin":
        for framework in FRAMEWORKS:
            libs += ["-framework", framework]

    missing = []
    for mode, settings in (("default", {}), ("off", {"BENDER_WPO_ARRAY_REUSE": "0"}),
                           ("on", {"BENDER_WPO_ARRAY_REUSE": "1"}),
                           ("entry", {"BENDER_WPO_ARRAY_REUSE": "1", "BENDER_WPO_ARRAY_REUSE_ENTRY": "1"})):
        base = work / mode
        _, log = run(compiler, "--aot", FIXTURE, "--native", "--native-telemetry",
                     "--no-auto-pgo", "--no-jit", "-c", "-o", base, **settings)
        native_dir = work / f"{mode}-native"
        native = native_dir / "native.c"
        manifest = (native_dir / "native-executors.txt").read_text().splitlines()
        rows = [line.split() for line in manifest]
        executors = {row[1]: row[0] for row in rows if len(row) == 2}
        kernels = {}
        for name in ("reuse-scan", "changed-index"):
            loop = re.search(rf"^loop-strip {name} (\d+)\.\.\d+ admitted$", log, re.MULTILINE)
            assert loop and name in executors, f"{mode}: no strip emitted for {name}\n{log}"
            kernels[name] = f"nxls_nx_{executors[name]}_{loop[1]}"

        enabled = mode in ("on", "entry")
        code = native.read_text()
        assert ("/* array reuse entry guard */" in code) == (mode == "entry")
        has_marker = MARKER in code
        if enabled and not has_marker:
            missing.append("generated C marker")
        if not enabled:
            assert not has_marker, f"{mode}: array reuse marker found"

        image = work / f"{mode}-linked"
        launcher = base.with_suffix(".c")
        run(*cc, "-DBENDER_AOT_NATIVE_INIT", launcher, native, *libs, "-o", image)
        for case, expected in oracle.items():
            actual, diagnostics = run(image, case, **settings)
            assert actual == expected, (mode, case, actual, expected)
            stem = kernels["changed-index" if case == "index" else "reuse-scan"]
            if case in ("disjoint", "index", "scheduled", "alias-dst", "alias-out", "tuple"):
                check_strip(stem, diagnostics, case)
            check_reuse(mode, case, diagnostics, missing)

        fp = work / f"{mode}-fp"
        run(*cc, "-I", native_dir, f"-DARRAY_REUSE_CODE=nx_{executors['reuse-scan']}_code",
            FP_TEST, *libs, "-o", fp)
        _, diagnostics = run(fp, FIXTURE.read_text(), **settings)
        check_strip(kernels["reuse-scan"], diagnostics, "fp")
        check_reuse(mode, "fp", diagnostics, missing)
        for offset in ("0", "1"):
            _, diagnostics = run(fp, FIXTURE.read_text(), offset, **settings)
            check_strip(kernels["reuse-scan"], diagnostics, "overlap")
            check_reuse(mode, "overlap", diagnostics, missing)

        if enabled:
            boxed = work / "boxed"
            run(*cc, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NATIVE_LOOP_STRIPS=0",
                launcher, native, *libs, "-o", boxed)
            for case, expected in oracle.items():
                actual, diagnostics = run(boxed, case, BENDER_NATIVE_FORCE_DEOPT="1", **settings)
                assert actual == expected, ("forced boxed", case, actual, expected)
                assert not re.search(r"^loop-strip-probe ", diagnostics, re.MULTILINE), diagnostics
                assert not any(map(int, REUSED.findall(diagnostics))), diagnostics
        print(f"{mode}: linked values, mutations, recovery, scheduling and FP status match VM",
              flush=True)

    assert not missing, "enabled array read reuse missing: " + ", ".join(missing)
    print("WPO array reuse: emitted and executed only on eligible reads")


def check_strip(stem, diagnostics, case):
    match = re.search(rf"^loop-strip-probe {stem} refused=\d+ exits=(\d+) interrupts=(\d+)$",
                      diagnostics, re.MULTILINE)
    assert match and int(match[1]) > 0, (case, "expected a strip exit", diagnostics)
    if case == "scheduled":
        assert int(match[2]) > 0, (case, "expected a strip interrupt", diagnostics)


def check_reuse(mode, case, diagnostics, missing):
    counts = list(map(int, REUSED.findall(diagnostics)))
    if mode not in ("on", "entry"):
        assert not any(counts), (mode, case, diagnostics)
    elif case in ("disjoint", "scheduled", "fp"):
        if not any(counts):
            missing.append(f"{case} positive reuse probe")
    elif case in ("alias-dst", "alias-out", "tuple", "index", "overlap"):
        if not counts:
            missing.append(f"{case} zero reuse probe")
        assert not any(counts), (mode, case, "ineligible read was reused", diagnostics)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-array-reuse-") as folder:
        check(Path(folder))
