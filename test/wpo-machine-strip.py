"""AI-authored linked regression for WPO AOT arithmetic inside loop strips.

Requires Python 3, Clang, /usr/bin/openssl, and an AArch64 binary64 NaN-boxing
native-executors build with work-profile telemetry. Run
`python3 -B test/wpo-machine-strip.py`; WPO_MACHINE_BUILD and BENDER_TOOLS
may select an existing build and its tools.
"""

import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-machine-strip.ben"
KERNELS = {
    "fp": "strip-fp",
    "payload": "strip-payload",
    "branch": "strip-branch",
    "mutation": "strip-shift",
    "scheduled": "strip-spin",
    "owner-spec": "strip-owner",
    "owner-generic": "strip-owner",
    "join": "strip-join",
}
ARITHMETIC = {
    f"JOP_{op}{suffix}"
    for op in ("ADD", "SUBTRACT", "MULTIPLY", "DIVIDE")
    for suffix in ("", "_NUM", "_IMMEDIATE")
}

# These linked cases distinguish quiet NaN order, signaling NaN precedence,
# and the integer-shadow owner's execution from the generic twin.
# AI-authored by OpenAI GPT-6.2 Sol Fast.
PAYLOAD_RESULT = b"""\
mul-left 7ff8000000000011
mul-right fff8000000000022
add-left 7ff8000000000011
add-right fff8000000000022
mul-signal 7ff8000000000033
add-signal 7ff8000000000033
"""
RAW_COUNTS = {
    # Six seven-iteration calls and one zero-trip call.
    "fp": dict.fromkeys(range(4, 8), 42),
    "payload": dict.fromkeys(range(4, 8), 8),
    # The second run executes even on the iteration that breaks.
    "branch": {**dict.fromkeys(range(6, 9), 128 + 5), **dict.fromkeys(range(9, 12), 270)},
    # Eight alias iterations, then 135 computations (including the growing
    # write), then 133 computations before the first bad element.
    "mutation": dict.fromkeys(range(5, 8), 8 + 135 + 133),
    "scheduled": dict.fromkeys(range(7, 11), 6001),
    # PC 7 belongs to the integer emitter only in the speculative twin.
    "owner-spec": {5: 5, 6: 5},
    "owner-generic": {5: 6, 6: 6, 7: 6},
}
SEMANTIC_COUNTS = {
    **RAW_COUNTS,
    # A proved but boxed induction increment can join its guarded neighbors.
    # Check its own original PC too. AI-authored by OpenAI GPT-6.3 Astra.
    "fp": dict.fromkeys(range(4, 8), 42),
    # Conditional break capture covers both runs, including the final
    # iteration before each exit. AI-authored by OpenAI GPT-6.3 Astra.
    "branch": RAW_COUNTS["branch"],
    "join": {6: 123, 7: 123, 8: 257, 9: 257, 10: 257},
}
NEW_OPS = {
    "payload": {4: "MULTIPLY", 5: "ADD", 6: "DIVIDE_IMMEDIATE", 7: "ADD_IMMEDIATE"},
    "owner-spec": {5: "MULTIPLY", 6: "DIVIDE_IMMEDIATE"},
    "owner-generic": {5: "MULTIPLY", 6: "DIVIDE_IMMEDIATE", 7: "ADD_IMMEDIATE"},
}


def check_sites(mode, case, data, expected, regions=False):
    assert data["dropped"] == data["truncated"] == 0, (mode, case)
    active = [row for row in data["sites"] if row["strip_ops"]]
    # Where both backends are enabled, these loops still retire their
    # arithmetic in the strip that owns the live locals.
    if not regions or case in NEW_OPS:
        assert not any(row["span_hits"] or row["span_misses"] for row in data["sites"]
                       if not regions or row["name"] == KERNELS[case]), (mode, case)
    counts = {}
    for row in active:
        pc = row["pc"]
        assert row["name"] == KERNELS[case] and row["op"] in ARITHMETIC, row
        assert 0 <= pc < row["words"] and pc not in counts and row["strip_ops"] > 0, row
        assert pc in expected, (mode, case, row, expected)
        if case in NEW_OPS:
            op = f"JOP_{NEW_OPS[case][pc]}"
            assert row["op"] in (op, f"{op}_NUM"), (mode, case, row)
        counts[pc] = row["strip_ops"]
    assert counts == expected, (mode, case, counts, expected)
    if expected and case != "join":
        assert any(row["op"] == "JOP_DIVIDE_IMMEDIATE" for row in active), (mode, case, active)
    if expected and case == "scheduled":
        # The contender collects while the strip-spin frame is parked at its
        # back edge. Parking and resuming must not lose or duplicate work.
        assert any(row["name"] == KERNELS[case] and row["op"] == "JOP_JUMP"
                   and row["interrupts"] > 0 for row in data["sites"]), (mode, case)
    print(f"{mode} {case}: {sum(counts.values())} strip ops at {len(counts)} original PCs")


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
        return result

    oracle = {case: run(compiler, "--no-jit", SOURCE, case).stdout for case in KERNELS}
    assert b"negative-zero 8000000000000000\n" in oracle["fp"]
    assert b"negative-infinity fff0000000000000\n" in oracle["fp"]
    assert b"quiet-nan 7ff8000000000022\n" in oracle["fp"]
    assert b"signaling-nan 7ff8000000000011\n" in oracle["fp"]
    assert b"zero-trip 7ff0000000000011\n" in oracle["fp"]
    assert oracle["payload"] == PAYLOAD_RESULT, oracle["payload"]
    assert oracle["owner-spec"] == b'(8 0 "3f2511e8d2b3183b")\n'
    assert oracle["owner-generic"] == b'(9 1 "3efc17e118eecaf9")\n'
    assert b":arithmetic-error\n" in oracle["mutation"]
    assert b"@[:start :collected :finish]" in oracle["scheduled"]

    def check_app(app, mode, expected, settings, regions=False):
        for case, pcs in expected.items():
            report = work / f"{mode}-{case}.json"
            actual = run(app, "--work-profile", report, case, **settings).stdout
            assert actual == oracle[case], (mode, case, actual, oracle[case])
            data = json.loads(report.with_suffix(".json.sites.json").read_text())
            check_sites(mode, case, data, pcs, regions)

    # The ordinary C strip may commute NaNs. Test the dual-payload case
    # with the pinned adapter or with the enclosing strip disabled.
    for mode, feature, loop_strip in (("off", "0", "1"), ("no-loop-strip", "1", "0"),
                                      ("on", "1", "1")):
        settings = dict(BENDER_WPO_AOT_STRIPS=feature, BENDER_NATIVE_LOOP_STRIP=loop_strip)
        app = work / mode
        run(compiler, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
            "--no-incremental", "-o", app, **settings)
        expected = {case: counts if mode == "on" else {} for case, counts in RAW_COUNTS.items()
                    if case != "payload" or mode != "off"}
        check_app(app, mode, expected, settings)
    print("WPO AOT machine strips: linked parity and site counts passed")

    # The semantic consumer may only use a verified subset of the runs
    # above. Its standalone mode must leave boxed continuations untouched.
    # AI-authored by OpenAI GPT-6.3 Astra.
    # Reuse the output path and incremental cache across switch changes.
    # Require an actual warm inference hit after disabling the adapter and
    # on the final re-enable. AI-authored by OpenAI GPT-6.2 Sol Fast.
    app = work / "semantic"
    for mode, local, loop, strip, adapter, regions, raw in (
        ("semantic",          "1", "1", "1", "1", "0", "0"),
        ("no-adapter",        "1", "1", "1", "0", "0", "0"),
        ("no-local",          "0", "1", "1", "1", "0", "0"),
        ("no-loop-numbers",   "1", "0", "1", "1", "0", "0"),
        ("no-strip",          "1", "1", "0", "1", "0", "0"),
        ("with-regions",      "1", "1", "1", "1", "1", "0"),
        ("raw-and-semantic",  "1", "1", "1", "1", "0", "1"),
        ("semantic-restored", "1", "1", "1", "1", "0", "0"),
    ):
        enabled = mode in ("semantic", "with-regions", "semantic-restored")
        settings = dict(BENDER_WPO_LOCAL_NUMBERS=local, BENDER_WPO_LOOP_NUMBERS=loop,
                        BENDER_WPO_LOCAL_STRIPS=adapter, BENDER_NATIVE_LOOP_STRIP=strip,
                        BENDER_WPO_AOT_REGIONS=regions, BENDER_WPO_AOT_LOCAL_NUMBERS=regions,
                        BENDER_WPO_AOT_STRIPS=raw, BENDER_WPO_NOTES="1",
                        BENDER_WPO_INCREMENTAL="1")
        build = run(compiler, "build", SOURCE, "--production", "--no-pgo", "--no-jit",
                    "-o", app, **settings)
        if mode in ("no-adapter", "semantic-restored"):
            assert re.search(rb"wpo-incremental-summary hits=[1-9][0-9]*\b", build.stderr), (
                mode, build.stderr.decode())
        code = (work / "semantic-native/native.c").read_text()
        assert ("/* WPO local strip arithmetic */" in code) == enabled, mode
        assert ("/* checked machine strip at " in code) == (enabled or raw == "1"), mode
        assert ("#define NX_MACHINE_SPANS_" in code) == (regions == "1"), mode
        assert "/* WPO local binary64 storage */" not in code
        if enabled:
            expected = SEMANTIC_COUNTS
        elif raw == "1":
            expected = RAW_COUNTS
        else:
            expected = {case: {} for case in SEMANTIC_COUNTS if case != "payload" or strip == "0"}
        check_app(app, mode, expected, settings, regions == "1")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-machine-strip-", dir=ROOT.parent) as folder:
        check(Path(folder))
