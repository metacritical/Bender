"""AI-authored linked differential for bounded WPO array transfer.

Run python3 -B test/wpo-array-transfer.py on a native-executors host with
ev support and a C compiler. WPO_MACHINE_BUILD selects the CLI, headers
and archive. BENDER_TOOLS selects the AOT tools when testing them separately.
CC and WPO_MACHINE_CLIBS override link settings; set
BENDER_AOT_TEST_ROOT to an existing directory to retain artifacts.
"""

import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-array-transfer.ben"
C_FIXTURE = ROOT / "test/c/wpo-array-transfer.c"
MARKER = b"/* WPO array transfer */"
COPIED = re.compile(rb"^array-transfer: copied=([1-9][0-9]*)\r?\n", re.M)
EXPECTED_SITES = {"copy-call", "copy-in", "copy-get"}
# Each positive case invokes one site once. Account in copied elements,
# so accepting only a suffix could not pass the max-boundary test.
POSITIVE = {"call": 3, "min": 1, "max": 128, "alias": 2}
FALLBACK = ("empty", "shifted", "types", "nonnumeric", "nonfinite",
            "bounds", "indices", "scheduled-error")
# The initial range is refused, but a later entry may copy the shortened
# suffix after a boxed iteration or a scheduler turn.
SUFFIX = {"over-limit": 128, "scheduled": 127}
CASES = (*POSITIVE, *FALLBACK, *SUFFIX)


def executor_sites(generated):
    native = (generated / "native.c").read_bytes()
    ids = dict(line.split(" ", 1)[::-1] for line in
               (generated / "native-executors.txt").read_text().splitlines())
    counts = {}
    for name in EXPECTED_SITES | {"shifted-copy"}:
        if name not in ids or not ids[name].isdecimal():
            raise RuntimeError(f"{generated}: missing executor ID for {name}")
        symbol = ("nx_" + ids[name]).encode()
        _, start, body = native.partition(b"static BenderNativeStep " + symbol + b"(")
        body, end, _ = body.partition(b"static const BenderNativeCode " + symbol + b"_code =")
        if not start or not end:
            raise RuntimeError(f"{generated}: missing boxed executor for {name}")
        counts[name] = body.count(MARKER)
    return native.count(MARKER), counts, ids["copy-in"], ids["copy-call"]


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    tools = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
    cli = build / "bender"
    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    bind = [build / "libbender.a", *libs]
    flags = [
        "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
        "-UNDEBUG", "-DBENDER_AOT_TRAINED=1", "-DBENDER_NATIVE_TELEMETRY=0",
        "-DBENDER_WPO_ARRAY_TRANSFER_PROBE", "-DBENDER_NATIVE_LOOP_STRIPS=0",
        "-I", build, "-I", build.parent / "src/include", "-I", build.parent / "src/conf",
    ]
    cache = work / "cache"
    cache.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(
        LC_ALL="C", BENDER_TOOLS=str(tools), BENDER_NO_PROFILE="1", BENDER_JIT="off",
        BENDER_TIMESLICE="0", BENDER_SCHED_FAIRTICK="0", BENDER_QUANTUM_REFILL="0",
        BENDER_NATIVE_EXECUTORS="1", BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0",
        BENDER_NATIVE_CONT_STATIC="0", BENDER_NATIVE_MAIN_REGION="0",
        BENDER_NATIVE_PRIVATE_CALLS="0", BENDER_NATIVE_SCALAR_STRIPS="0",
        BENDER_NATIVE_LOOP_STRIP="0", BENDER_NATIVE_LOOP_STRIPS="0",
        BENDER_WPO_INCREMENTAL="0",
        XDG_CACHE_HOME=str(cache), TMPDIR=str(work),
    )

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=180)
        if result.returncode or b"registration refused" in result.stderr:
            raise RuntimeError(f"{argv}: exit {result.returncode}\n"
                               f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}")
        return result

    oracle = {case: run(cli, "--no-jit", FIXTURE, case, BENDER_NATIVE_EXECUTORS="0")
              for case in CASES}
    problems = []

    def probe(result, label, case, expected_out=b"", expected_err=b"",
              minimum=0, maximum=0):
        rows = [int(x) for x in COPIED.findall(result.stderr)]
        actual = (result.stdout, COPIED.sub(b"", result.stderr))
        if actual != (expected_out, expected_err):
            raise RuntimeError(f"{label}/{case}: expected {(expected_out, expected_err)!r}, "
                               f"got {actual!r}")
        if not minimum <= sum(rows) <= maximum or len(rows) > 1:
            problems.append(f"{label}/{case}: expected one site's total in {minimum}..{maximum}, "
                            f"got {rows!r}")
        return sum(rows)

    def compare(image, label, **settings):
        hits = {}
        for case, expected in oracle.items():
            minimum = POSITIVE.get(case, 0) if label == "on" else 0
            maximum = SUFFIX.get(case, minimum) if label == "on" else 0
            count = probe(run(image, case, **settings), label, case,
                          expected.stdout, expected.stderr, minimum, maximum)
            if count:
                hits[case] = count
        print(f"{label}: VM parity for {len(oracle)} cases; copied {hits}", flush=True)

    def link(program, launcher, native, *extra_flags):
        run(*cc, *flags, "-DBENDER_AOT_NATIVE_INIT", *extra_flags,
            launcher, native, *bind, "-o", program)

    for label, opt_in in (("unset", None), ("off", "0"), ("on", "1")):
        output = work / label
        settings = {} if opt_in is None else {"BENDER_WPO_ARRAY_TRANSFER": opt_in}
        run(cli, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", output, **settings)
        generated = work / f"{label}-native"
        native = generated / "native.c"
        launcher = output.with_suffix(".c")
        total, counts, copy_in, copy_call = executor_sites(generated)
        if label == "on":
            wanted = dict.fromkeys(EXPECTED_SITES, 1) | {"shifted-copy": 0}
            if total != len(EXPECTED_SITES) or counts != wanted:
                problems.append(f"on: expected {MARKER.decode()} at {wanted}, "
                                f"got {total} markers at {counts}")
        elif total:
            problems.append(f"{label}: unexpectedly emitted {total} {MARKER.decode()} markers")

        link(output, launcher, native)
        compare(output, label)
        if label != "on":
            continue

        compare(output, "forced-deopt", BENDER_NATIVE_FORCE_DEOPT="1")
        full_barrier = work / "full-barrier"
        link(full_barrier, launcher, native, "-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1")
        compare(full_barrier, "full-barrier")
        census = work / "census"
        link(census, launcher, native, "-DBENDER_NATIVE_RETIRE_CENSUS=1")
        compare(census, "census")

        # The normal archive does not export the commit-probe PUT ABI.
        # Compile the real generated source in that mode and check that
        # no transfer probe survives into its object.
        commit_obj = work / "commit-probe.o"
        run(*cc, *flags, "-DBENDER_NATIVE_COMMIT_PROBE=1", "-c", native, "-o", commit_obj)
        if b"array-transfer: copied=" in commit_obj.read_bytes():
            problems.append("commit-probe: generated code can still report a transfer")

        seam = work / "seam"
        run(*cc, *flags, "-I", generated, f"-DARRAY_TRANSFER_CODE=nx_{copy_in}_code",
            "-DBENDER_WPO_ARRAY_TRANSFER_RETIRE_TEST",
            "-DBENDER_NATIVE_RETIRE_CENSUS=1", f"-DARRAY_CALL_CODE=nx_{copy_call}_code",
            f"-DARRAY_CALL_RETIRED=nx_{copy_call}_retired",
            C_FIXTURE, *bind, "-o", seam)
        probe(run(seam, FIXTURE, "full-frame"), "C differential", "full-frame", minimum=3, maximum=3)
        for case in ("overlap", "room", "room-exact"):
            probe(run(seam, FIXTURE, case), "C differential", case)

    if problems:
        raise SystemExit("\n".join(problems))
    print("WPO array transfer: guarded sites, live counts, VM parity and C differential passed")


if __name__ == "__main__":
    retention = os.environ.get("BENDER_AOT_TEST_ROOT")
    parent = Path(retention).resolve() if retention else ROOT.parent
    scratch = Path(tempfile.mkdtemp(prefix="wpo-array-transfer-", dir=parent))
    try:
        qualify(scratch)
    finally:
        if retention:
            print(f"WPO array transfer artifacts: {scratch}", flush=True)
        else:
            shutil.rmtree(scratch)
