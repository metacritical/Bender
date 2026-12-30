"""AI-authored linked regression for WPO AOT arithmetic inside loop strips.

Requires Python 3, Clang, and an AArch64 binary64 NaN-boxing native-executors
build with work-profile telemetry. Run `python3 -B test/wpo-machine-strip.py`;
WPO_MACHINE_BUILD and BENDER_TOOLS may select an existing build and its tools.
"""

import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-machine-strip.ben"
KERNELS = {
    "fp": "strip-fp",
    "branch": "strip-branch",
    "mutation": "strip-shift",
    "scheduled": "strip-spin",
}
ARITHMETIC = {
    f"JOP_{op}{suffix}"
    for op in ("ADD", "SUBTRACT", "MULTIPLY", "DIVIDE")
    for suffix in ("", "_NUM", "_IMMEDIATE")
}


def check_sites(case, data, enabled):
    assert data["dropped"] == data["truncated"] == 0, case
    # Boxed spans are a separate backend and are disabled in this test.
    assert not any(row["span_hits"] for row in data["sites"]), case
    active = [row for row in data["sites"] if row["strip_ops"]]
    if not enabled:
        assert not active, (case, active)
        return

    counts = {}
    for row in active:
        pc = row["pc"]
        assert row["name"] == KERNELS[case] and row["op"] in ARITHMETIC, row
        assert 0 <= pc < row["words"] and pc not in counts and row["strip_ops"] > 0, row
        counts[pc] = row["strip_ops"]
    assert any(row["op"] == "JOP_DIVIDE_IMMEDIATE" for row in active), (case, active)

    if case == "fp":
        # Six seven-iteration calls and one zero-trip call.
        assert counts == dict.fromkeys(range(4, 8), 42), (case, counts)
    elif case == "branch":
        # The first run is entered 128 + 5 times; the target run is reached
        # on every iteration, including the iteration that breaks.
        assert counts == {**dict.fromkeys(range(6, 9), 133),
                          **dict.fromkeys(range(9, 12), 270)}, (case, counts)
    elif case == "mutation":
        # Eight alias iterations, 135 computations (including the value for
        # the growing write), then 133 until the bad element. The index
        # increment is outside this run.
        assert counts == dict.fromkeys(range(5, 8), 8 + 135 + 133), (case, counts)
    else:
        # The contender collects while the strip-spin frame is parked at its
        # back edge. Parking and resuming must not lose or duplicate work.
        assert counts == dict.fromkeys(range(7, 11), 6001), (case, counts)
        assert any(row["name"] == KERNELS[case] and row["op"] == "JOP_JUMP"
                   and row["interrupts"] > 0 for row in data["sites"]), case
    print(f"{case}: {sum(counts.values())} strip ops at {len(counts)} original PCs")


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(TOOLS), BENDER_WPO_SITES="1", BENDER_JIT="off",
               BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
               BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1", XDG_CACHE_HOME=str(work / "cache"))
    compiler = BUILD / "bender"

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings},
                                stdin=subprocess.DEVNULL, capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result.stdout

    oracle = {case: run(compiler, "--no-jit", SOURCE, case) for case in KERNELS}
    assert b"negative-zero 8000000000000000\n" in oracle["fp"]
    assert b"negative-infinity fff0000000000000\n" in oracle["fp"]
    assert b"quiet-nan 7ff8000000000022\n" in oracle["fp"]
    assert b"signaling-nan 7ff8000000000011\n" in oracle["fp"]
    assert b"zero-trip 7ff0000000000011\n" in oracle["fp"]
    assert b":arithmetic-error\n" in oracle["mutation"]
    assert b"@[:start :collected :finish]" in oracle["scheduled"]

    for mode, feature, loop_strip in (("off", "0", "1"), ("no-loop-strip", "1", "0"),
                                      ("on", "1", "1")):
        settings = dict(BENDER_WPO_AOT_STRIPS=feature, BENDER_NATIVE_LOOP_STRIP=loop_strip)
        app = work / mode
        run(compiler, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
            "--no-incremental", "-o", app, **settings)
        for case, expected in oracle.items():
            report = work / f"{mode}-{case}.json"
            actual = run(app, "--work-profile", report, case, **settings)
            assert actual == expected, (mode, case, actual, expected)
            data = json.loads(report.with_suffix(".json.sites.json").read_text())
            check_sites(case, data, enabled=mode == "on")
    print("WPO AOT machine strips: linked parity and site counts passed")

    # The semantic consumer may only use a verified subset of the runs
    # above. Its standalone mode must leave boxed continuations untouched.
    # AI-authored by OpenAI GPT-6.3 Astra.
    oracle["join"] = run(compiler, "--no-jit", SOURCE, "join")
    for mode, local, strip, adapter, regions in (("no-local", "0", "1", "1", "0"),
                                                 ("no-strip", "1", "0", "1", "0"),
                                                 ("no-adapter", "1", "1", "0", "0"),
                                                 ("semantic", "1", "1", "1", "0"),
                                                 ("with-regions", "1", "1", "1", "1")):
        enabled = mode in ("semantic", "with-regions")
        settings = dict(BENDER_WPO_LOCAL_NUMBERS=local, BENDER_WPO_LOOP_NUMBERS="1",
                        BENDER_WPO_LOCAL_STRIPS=adapter, BENDER_NATIVE_LOOP_STRIP=strip,
                        BENDER_WPO_AOT_REGIONS=regions, BENDER_WPO_AOT_LOCAL_NUMBERS=regions,
                        BENDER_WPO_NOTES="1")
        app = work / mode
        run(compiler, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
            "--no-incremental", "-o", app, **settings)
        code = (work / f"{mode}-native/native.c").read_text()
        assert ("/* WPO local strip arithmetic */" in code) == enabled
        assert ("#define NX_MACHINE_SPANS_" in code) == (regions == "1")
        assert "/* WPO local binary64 storage */" not in code
        for case, expected in oracle.items():
            report = work / f"{mode}-{case}.json"
            actual = run(app, "--work-profile", report, case, **settings)
            assert actual == expected, (mode, case, actual, expected)
            data = json.loads(report.with_suffix(".json.sites.json").read_text())
            assert data["dropped"] == data["truncated"] == 0
            if regions == "0":
                assert not any(r["span_hits"] or r["span_misses"] for r in data["sites"])
            counts = {r["pc"]: r["strip_ops"] for r in data["sites"] if r["strip_ops"]}
            assert all(r["name"] == KERNELS.get(case, "strip-join") and r["op"] in ARITHMETIC
                       for r in data["sites"] if r["strip_ops"])
            print(mode, case, counts)
            if not enabled:
                assert not counts, (mode, counts)
            elif case == "fp":
                # A proved but boxed induction increment can join its
                # guarded neighbors. Check its own original PC too.
                # AI-authored by OpenAI GPT-6.3 Astra.
                assert counts == dict.fromkeys(range(4, 8), 42), counts
            elif case == "branch":
                assert not counts, counts  # Early break still refuses capture.
            elif case == "mutation":
                assert counts == dict.fromkeys(range(5, 8), 276), counts
            elif case == "scheduled":
                assert counts == dict.fromkeys(range(7, 11), 6001), counts
                assert any(r["name"] == "strip-spin" and r["interrupts"] for r in data["sites"])
            elif case == "join":
                assert counts == {6: 123, 7: 123, 8: 257, 9: 257, 10: 257}, counts


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-machine-strip-", dir=ROOT.parent) as folder:
        check(Path(folder))
