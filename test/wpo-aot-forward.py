"""AI-authored linked Stage 1 AOT forwarding regression.

Requires Clang and a native-executors build on a supported binary64 NaN-boxing
host. Run `make NATIVE_EXECUTORS=1 test-wpo-aot-forward` or run this linked
check directly with `python3 -B test/wpo-aot-forward.py`. WPO_MACHINE_BUILD
and BENDER_TOOLS may override the build and tools directories. Add `--i32`
to compare checked signed forwarding with its binary64 control.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import statistics
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
COMPILER = BUILD / "bender"
SOURCE = ROOT / "test/fixtures/wpo-aot-forward.ben"
PLANS = ("forward-arithmetic", "forward-loop", "forward-peer")
CALLERS = (*PLANS, "forward-peer-twin")
CHILDREN = {"arithmetic-child", "loop-child", "peer-child", "peer-twin-child"}
EXPECTED = {
    "ordinary": b"46\n-11\n-11\n46\n12\n13\n-0x0p+0\n10\n13\n4\n5\n",
    "guard": b"-9\n1\ntrue\n12\n12\n",
    "gc": b"928\n",
}


def check_i32(work, run, build, profile_sites):
    """Require raw child arguments/result and observe each refusal replay in the VM.

    AI-authored by OpenAI GPT-6.2 Sol Fast.
    """
    source = ROOT / "test/fixtures/wpo-aot-forward-i32.ben"
    caller, child = "forward-i32", "forward-i32-child"
    cases = {
        "hit": b"-17\n",
        "overflow": b"2147483648\n",
        "negative-zero": b"-0x0p+0\n",
    }
    for mode, expected in cases.items():
        assert run(COMPILER, "--no-jit", source, mode).stdout == expected, mode

    for width in ("f64", "i32"):
        enabled = str(int(width == "i32"))
        binary, plans, log = build(f"forward-{width}", "--wpo", "1", source=source,
                                   BENDER_WPO_GLOBAL_I32=enabled, BENDER_WPO_MACHINE_I32=enabled)
        generated = binary.with_name(binary.name + "-native")
        manifest = dict(line.split(" ", 1)[::-1] for line in
                        (generated / "native-executors.txt").read_text().splitlines())
        assert plans == [(manifest.get(caller), caller)] and child not in manifest, (log, manifest)
        ident = manifest[caller]
        native = (generated / "native.c").read_text()
        assert ("/* machine-i32:" in native) == (width == "i32"), width
        c_type = "int32_t" if width == "i32" else "double"
        child_symbol = f"machine_fn_forward_{ident}_child"
        assert (f"static int {child_symbol}(MachineRun *run, unsigned depth, "
                f"{c_type} arg_0, {c_type} arg_1, {c_type} *result)") in native, width
        if width == "i32":
            # Link the actual generated child and check its raw result and overflow boundary.
            probe = work / "i32-child-probe"
            libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
            run(os.environ.get("CC", "clang"), "-std=c99", "-O3", "-fno-trapping-math",
                "-ffp-contract=off", "-Werror=incompatible-function-pointer-types", "-UNDEBUG",
                "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
                "-iquote", ROOT / "src/core", "-I", generated,
                f"-DTEST_I32_CHILD={child_symbol}", ROOT / "test/c/test-wpo-aot-forward-i32.c",
                BUILD / "libbender.a", *libs, "-o", probe)
            run(probe)

        for mode, expected in cases.items():
            rows = profile_sites(binary, mode, expected)
            events = [r for r in rows if r["forward_hits"] or r["forward_misses"]]
            assert len(events) == 1, (width, mode, events)
            tail = events[0]
            assert tail["name"] == caller and tail["op"] == "JOP_TAILCALL", tail
            assert tail["pc"] == tail["words"] - 1, tail
            replay = width == "i32" and mode != "hit"
            assert (tail["forward_hits"], tail["forward_misses"]) == (int(not replay), int(replay)), tail
            assert tail["dispatches"] == int(replay), tail
            subtracts = sum(r["dispatches"] for r in rows
                            if r["name"] == child and r["op"] == "JOP_SUBTRACT")
            assert subtracts == int(replay), (width, mode, subtracts)
    print("AOT forwarding: raw i32 child ABI, integer hit, and VM replay of overflow and negative zero passed")


def check(work, output, i32=False):
    # The build CLI finds the archive and generated headers relative to its
    # tool path. Use a temporary layout so the build can be in another checkout.
    (work / "tools").symlink_to(TOOLS, target_is_directory=True)
    (work / "src").symlink_to(TOOLS.parent / "src", target_is_directory=True)
    (work / "build").symlink_to(BUILD, target_is_directory=True)
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(work / "tools"), BENDER_WPO_PGO="1",
               BENDER_WPO_AOT_MACHINE="0", BENDER_WPO_SITES="1",
               BENDER_JIT="off", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0",
               BENDER_NUM_THREADS="1", XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv, **settings):
        result = subprocess.run(argv, stdin=subprocess.DEVNULL, cwd=work, capture_output=True,
                                timeout=180, env={**env, **settings})
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result

    def build(name, wpo, forward, sites=True, *, source=SOURCE, **settings):
        binary = work / name
        result = run(COMPILER, "build", source, wpo, "--no-pgo", "--no-jit",
                     "--no-incremental", "-o", binary, BENDER_WPO_AOT_FORWARD=forward,
                     BENDER_WPO_SITES=str(int(sites)), **settings)
        log = (result.stdout + result.stderr).decode()
        plans = re.findall(r"^wpo-machine-forward (\d+) (\S+)(?: .*)?$", log, re.M)
        return binary, plans, log

    def profile_sites(binary, mode, expected, **settings):
        report = work / "work.json"
        sites = report.with_suffix(".json.sites.json")
        sites.unlink(missing_ok=True)
        result = run(binary, "--work-profile", report, mode, **settings)
        assert result.stdout == expected, (binary.name, mode, settings, result.stdout)
        data = json.loads(sites.read_text())
        assert data["dropped"] == data["truncated"] == 0
        return data["sites"]

    if i32:
        check_i32(work, run, build, profile_sites)
        return

    def profile(binary, mode, *, fallback=None, **settings):
        rows = profile_sites(binary, mode, EXPECTED[mode], **settings)
        events = [r for r in rows if r["forward_hits"] or r["forward_misses"]]
        assert all(r["op"] == "JOP_TAILCALL" and r["pc"] == r["words"] - 1
                   and r["name"] in CALLERS for r in events), events
        hits = {r["name"]: r["forward_hits"] for r in events if r["forward_hits"]}
        misses = sum(r["forward_misses"] for r in events)
        if binary.name != "forward":
            assert not events, events
        elif mode == "ordinary" and not settings:
            assert hits == {"forward-arithmetic": 4, "forward-peer": 1, "forward-peer-twin": 1}, events
            assert misses == 3 and all(r["name"] == "forward-loop" for r in events if r["forward_misses"]), events
        elif mode == "guard":
            assert not hits and misses == 4, events
        elif settings.get("BENDER_NATIVE_FORCE_DEOPT") or settings.get("BENDER_TIMESLICE"):
            assert not hits, events
        print(binary.name, mode, settings, "forwarded", sum(hits.values()), "refused", misses)
        for caller in (CALLERS if mode != "gc" else CALLERS[:2]):
            caller_rows = [row for row in rows if row["name"] == caller]
            # The VM still executes CLOSURE and accounts for the allocation
            # on every entry, including successful forwards.
            assert any(row["pc"] == 0 and row["dispatches"] for row in caller_rows), (caller, caller_rows)
            assert all(row["machine_hits"] == row["machine_misses"] == 0 for row in caller_rows), caller_rows
        # Independently verify the caller counters against child activity.
        if fallback is not None:
            entered = {row["name"] for row in rows if row["name"] in CHILDREN
                       and (row["dispatches"] or row["entries"])}
            assert entered == fallback, (mode, settings, entered)

    for mode, oracle in EXPECTED.items():
        assert run(COMPILER, "--no-jit", SOURCE, mode).stdout == oracle, mode

    for name, wpo, forward in (("disabled", "--wpo", "0"), ("no-wpo", "--no-wpo", "1")):
        binary, plans, log = build(name, wpo, forward)
        assert not plans, log
        profile(binary, "ordinary", fallback=CHILDREN)
    print("AOT forwarding: VM oracle and both disabled linked controls passed")

    binary, plans, log = build("forward", "--wpo", "1")
    assert sorted(name for _, name in plans) == sorted(PLANS), log
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (work / "forward-native/native-executors.txt").read_text().splitlines())
    assert sorted(plans) == sorted((manifest[name], name) for name in PLANS), log
    assert "forward-peer-twin" not in manifest and "loop-child" in manifest, manifest
    # The loop child has its own published executor. It wins on its first
    # invocation, while the two lazy peer names share one forwarding entry.
    profile(binary, "ordinary", fallback={"loop-child"})
    profile(binary, "guard", fallback=CHILDREN)
    profile(binary, "ordinary", fallback=CHILDREN, BENDER_NATIVE_FORCE_DEOPT="1")
    profile(binary, "ordinary", fallback=CHILDREN, BENDER_TIMESLICE="1")
    gc = {"BENDER_GC_VERIFY": "1", "BENDER_HEAP_VERIFY": "1"}
    assert run(COMPILER, "--no-jit", SOURCE, "gc", **gc).stdout == EXPECTED["gc"]
    profile(binary, "gc", **gc)
    print("AOT forwarding: linked results, guards, forced deopt, time slicing and GC passed")
    if not output:
        return

    revision = subprocess.check_output(["git", "-C", ROOT, "rev-parse", "HEAD"], text=True).strip()
    version = run(COMPILER, "-v").stdout.decode().strip()
    assert revision.startswith(version.split("-")[-1])
    assert not subprocess.check_output(["git", "-C", ROOT, "status", "--porcelain"])
    expected = b"11200000\n"
    assert run(COMPILER, "--no-jit", SOURCE, "repeat").stdout == expected
    # Instrumented control counts attempts on the actual timed workload.
    report = work / "repeated.json"
    assert run(binary, "--work-profile", report, "repeat").stdout == expected
    data = json.loads(Path(str(report) + ".sites.json").read_text())
    assert data["dropped"] == data["truncated"] == 0
    hits = sum(r["forward_hits"] for r in data["sites"])
    misses = sum(r["forward_misses"] for r in data["sites"])
    assert hits > 0 and hits + misses == 400000, (hits, misses)
    arms = ["off", "on"]
    hashes = {}

    def timed(arm):
        start = time.perf_counter_ns()
        result = run(work / arm, "repeat", BENDER_WPO_SITES="0")
        ms = (time.perf_counter_ns() - start) / 1e6
        assert result.stdout == expected, result
        assert not result.stderr or re.fullmatch(
            rb"native_init: registered [1-9][0-9]* wrappers\n", result.stderr), result
        return ms

    for i, arm in enumerate(arms):
        exe, plans, log = build(arm, "--wpo", str(i), sites=False)
        assert bool(plans) == bool(i), log
        code = (work / (arm + "-native/native.c")).read_bytes()
        assert b"BENDER_WORK_FORWARD_HIT" not in code
        hashes[arm] = hashlib.sha256(code).hexdigest()
        timed(arm)
    blocks = [{a: timed(a) for a in (arms[::-1] if i % 2 else arms)} for i in range(10)]
    medians = {a: statistics.median(b[a] for b in blocks) for a in arms}
    wins = sum(b["on"] < b["off"] for b in blocks)
    result = dict(revision=revision, compiler=version, native_sha256=hashes, hits=hits,
                  misses=misses, blocks_ms=blocks, median_ms=medians, wins=wins)
    with output.open("x") as f:
        json.dump(result, f, indent=2)
        f.write("\n")
    print("AOT forwarding", hits, "hits", misses, "misses", medians, "wins", wins)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--out", type=Path, help="also time ten alternating blocks and write JSON")
    mode.add_argument("--i32", action="store_true", help="require checked signed forwarding and VM replay")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="aot-forward-", dir=ROOT.parent) as folder:
        check(Path(folder), args.out, args.i32)
