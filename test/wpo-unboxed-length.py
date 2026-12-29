"""AI-authored linked differential for guarded array LEN calls.

Run with python3 -B test/wpo-unboxed-length.py on a host with native
executors and a C compiler. WPO_MACHINE_BUILD selects a matching build
directory (CLI, headers and archive); CC and WPO_MACHINE_CLIBS override the
compiler and runtime libraries. Set BENDER_AOT_TEST_ROOT to retain artifacts.
"""

import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-unboxed-length.ben"
MARKER = b"/* WPO guarded array length call */"
CALLERS = ("plain-caller", "scaled-caller", "paired-caller")
# A cold call may refuse (for instance, when GC is due). Each accepted
# call can count at most once. Fallback-only cases must print no length row.
CASES = {
    "plain": 32,
    "scaled": 32,
    "paired": 64,
    "nonarray": 0,
    "errors": 0,
    "numeric-method": 0,
    "zero": 0,
    "scheduled": 4000,
}


def marked_callers(generated):
    native = (generated / "native.c").read_bytes()
    ids = {name: ident.encode() for ident, name in
           (line.split(" ", 1) for line in
            (generated / "native-executors.txt").read_text().splitlines())}
    marked = set()
    for caller in CALLERS:
        if caller not in ids:
            raise RuntimeError(f"{generated}: missing executor for {caller}")
        symbol = b"nx_" + ids[caller]
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated}: missing boxed executor body for {caller}")
        if MARKER in body:
            marked.add(caller)
    return native.count(MARKER), marked


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    cli = build / "bender"
    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    cache = work / "cache"
    cache.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(
        LC_ALL="C", BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_NATIVE_EXECUTORS="1",
        BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
        BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
        BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0",
        BENDER_NATIVE_LOOP_STRIPS="0", BENDER_WPO_INCREMENTAL="0",
        XDG_CACHE_HOME=str(cache), TMPDIR=str(work),
    )

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=180)
        if result.returncode:
            raise RuntimeError(
                f"{argv}: exit {result.returncode}\n"
                f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}"
            )
        return result

    def link(name, **settings):
        image = work / name
        generated = work / (name + "-native")
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", image, **settings)
        # Match the CLI's native link flags while allowing a separate,
        # internally consistent runtime build for qualification.
        run(*cc, "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
            "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1", "-DBENDER_NATIVE_TELEMETRY=0",
            "-DBENDER_WPO_UNBOXED_PROBE", "-DBENDER_NATIVE_LOOP_STRIPS=0",
            "-I", build, "-I", build.parent / "src/include", "-I", build.parent / "src/conf",
            image.with_suffix(".c"), generated / "native.c", build / "libbender.a",
            *libs, "-o", image)
        return image, marked_callers(generated)

    oracle = {case: run(cli, "--no-jit", FIXTURE, case) for case in CASES}
    variants = {
        "unset": {"BENDER_WPO_UNBOXED": "1"},
        "off": {"BENDER_WPO_UNBOXED": "1", "BENDER_WPO_UNBOXED_LENGTH": "0"},
        "parent-off": {"BENDER_WPO_UNBOXED": "0", "BENDER_WPO_UNBOXED_LENGTH": "1"},
        "on": {"BENDER_WPO_UNBOXED": "1", "BENDER_WPO_UNBOXED_LENGTH": "1"},
    }
    problems = []

    def check(image, label, **settings):
        hits = {}
        for case, ceiling in CASES.items():
            actual = run(image, case, **settings)
            if b"registration refused" in actual.stderr:
                raise RuntimeError(f"{label}/{case}: {actual.stderr!r}")
            program_err = re.sub(rb"^wpo-unboxed .*?\n", b"", actual.stderr, flags=re.M)
            expected = oracle[case]
            if (actual.stdout, program_err) != (expected.stdout, expected.stderr):
                raise RuntimeError(
                    f"{label}/{case}: expected {(expected.stdout, expected.stderr)!r}, "
                    f"got {(actual.stdout, program_err)!r}"
                )
            rows = re.findall(rb"^wpo-unboxed length=([^\r\n]*)$", actual.stderr, re.M)
            if label == "on" and ceiling:
                if len(rows) == 1 and re.fullmatch(rb"[1-9][0-9]*", rows[0]):
                    count = int(rows[0])
                    if count <= ceiling:
                        hits[case] = count
                        continue
                problems.append(f"on/{case}: expected 1..{ceiling} native hits, got {rows!r}")
            elif rows:
                problems.append(f"{label}/{case}: expected no length counter row, got {rows!r}")
        print(f"{label}: matched VM in {len(CASES)} cases; length hits {hits}")

    for label, settings in variants.items():
        image, (total, marked) = link(label, **settings)
        if label == "on":
            missing = set(CALLERS) - marked
            if missing:
                problems.append(f"on: missing guarded array length marker in {', '.join(sorted(missing))}")
        elif total:
            problems.append(f"{label}: emitted {total} guarded array length markers")
        check(image, label)
        if label == "on":
            check(image, "forced-deopt", BENDER_NATIVE_FORCE_DEOPT="1")
    if problems:
        raise SystemExit("\n".join(problems))
    print("WPO guarded array LEN: boxed call sites, live counts and VM fallback passed")


if __name__ == "__main__":
    retention = os.environ.get("BENDER_AOT_TEST_ROOT")
    parent = Path(retention).resolve() if retention else ROOT.parent
    scratch = Path(tempfile.mkdtemp(prefix="wpo-unboxed-length-", dir=parent))
    try:
        qualify(scratch)
    finally:
        if retention:
            print(f"WPO guarded array LEN artifacts: {scratch}", flush=True)
        else:
            shutil.rmtree(scratch)
