"""Check generated mixed-width loops against VM replay. AI-authored by OpenAI GPT-6.3 Astra.

The direct caller test checks state before VM replay. AI-authored by OpenAI GPT-6.2 Sol Fast.
Run via make test-wpo-shared-arrays NATIVE_EXECUTORS=1 on a native macOS/Linux host
with a C compiler and matching runtime archive.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CLI = BUILD / "bender"
SOURCE = ROOT / "test/fixtures/wpo-array-dense.ben"
CASES = ("limit", "oversized", "empty", "negative", "growth", "alias", "unused", "signed",
         "normal", "latch-limit", "latch-overflow")
WRITERS = b"/* WPO shared multiple writers */"
DENSE = b"/* WPO dense array storage */"
CALLER = "repeat-caller"
LEAF = "repeat-transform"


def check_codegen(generated, dense):
    code = (generated / "native.c").read_bytes()
    names = dict(line.split(" ", 1)[::-1]
                 for line in (generated / "native-executors.txt").read_text().splitlines())
    symbol = f"nx_{names[CALLER]}".encode()
    _, start, rest = code.partition(b"static BenderNativeStep " + symbol + b"(")
    body, end, _ = rest.partition(b"static const BenderNativeCode " + symbol + b"_code =")
    if (not start or not end or code.count(DENSE) != 2 * dense or code.count(WRITERS) != 2
            or body.count(DENSE) != dense or body.count(WRITERS) != 1):
        raise ValueError(f"dense={dense}: missing shared array helper or wrong storage")
    return names


def check_direct(work, generated, names, run):
    source = ROOT / "src"
    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = ["-lm", "-lpthread", "-ldl"]
    if sys.platform == "darwin":
        for framework in ("Metal", "Foundation", "MetalPerformanceShaders",
                          "MetalPerformanceShadersGraph", "IOSurface"):
            libs += ["-framework", framework]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", shlex.join(libs)))
    harness = work / "dense-direct"
    run(*cc, "-std=c99", "-UNDEBUG", "-O3", "-fwrapv", "-fno-math-errno",
        "-fno-trapping-math", "-ffp-contract=off", "-DBENDER_NATIVE_TELEMETRY=0",
        "-DBENDER_NATIVE_LOOP_STRIPS=0", "-I", generated, "-I", BUILD,
        "-I", source / "include", "-I", source / "conf", "-I", source / "core",
        f"-DDENSE_CALLER_CODE=nx_{names[CALLER]}_code", f"-DDENSE_LEAF_CODE=nx_{names[LEAF]}_code",
        ROOT / "test/c/wpo-array-dense.c", BUILD / "libbender.a", *libs, "-o", harness)
    result = run(harness, f"(do\n{SOURCE.read_text()}\n[{CALLER} {LEAF}])")
    print(result.stdout.decode(), end="", flush=True)


def qualify(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(LC_ALL="C", BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work), TMPDIR=str(work),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NATIVE_EXECUTORS="1",
               BENDER_WPO_INCREMENTAL="0", BENDER_WPO_PGO="1", BENDER_WPO_UNBOXED="1",
               BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_ARRAY_MATH="1", BENDER_WPO_ARRAY_MULTI="1",
               BENDER_CODEGEN_SUPEROPS="1", BENDER_SHARED_STACKS="0",
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
               BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
               BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
               BENDER_NATIVE_LOOP_STRIPS="0")

    def run(*args, **settings):
        r = subprocess.run(args, env={**env, **settings}, cwd=work, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=180)
        if r.returncode:
            raise RuntimeError((args, r.stdout[-2000:], r.stderr[-4000:]))
        return r

    oracle = {case: run(CLI, "--no-jit", SOURCE, case, BENDER_NATIVE_EXECUTORS="0") for case in CASES}
    for dense in (0, 1):
        image = work / f"image{dense}"
        run(CLI, "--aot", SOURCE, "--native", "--no-auto-pgo", "--no-jit", "-o", image,
            "--ldflags", "-DBENDER_WPO_UNBOXED_PROBE", BENDER_WPO_ARRAY_DENSE=str(dense))
        generated = work / f"{image.name}-native"
        names = check_codegen(generated, dense)
        for force in (0, 1):
            for case in CASES:
                r = run(image, case, BENDER_NATIVE_FORCE_DEOPT=str(force))
                stderr = re.sub(rb"^(?:native_init: registered \d+ wrappers|wpo-unboxed .*)\n", b"", r.stderr, flags=re.M)
                hits = re.findall(rb"^wpo-unboxed write=(\d+)$", r.stderr, re.M)
                commit = not force and (case in ("limit", "empty", "signed", "normal", "latch-limit") or
                                        (case == "unused" and not dense))
                if ((r.stdout, stderr) != (oracle[case].stdout, oracle[case].stderr)
                        or hits != ([b"1"] if commit else [])):
                    raise ValueError((case, dense, force, r.stdout, r.stderr, oracle[case].stdout))
            print(f"dense={dense} forced={force}: {len(CASES)} VM comparisons and counters matched",
                  flush=True)
        if dense:
            check_direct(work, generated, names, run)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT.parent, prefix="dense-") as folder:
        qualify(Path(folder))
