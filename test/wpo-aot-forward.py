"""AI-authored linked Stage 1 AOT forwarding regression.

Requires Clang and a native-executors build on a supported binary64 NaN-boxing
host. Run `make NATIVE_EXECUTORS=1 test-wpo-aot-forward` or run this linked
check directly with `python3 -B test/wpo-aot-forward.py`. WPO_MACHINE_BUILD
and BENDER_TOOLS may override the build and tools directories.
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


def check(work):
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

    def build(name, wpo, forward):
        binary = work / name
        result = run(COMPILER, "build", SOURCE, wpo, "--no-pgo", "--no-jit",
                     "--no-incremental", "-o", binary, BENDER_WPO_AOT_FORWARD=forward)
        log = (result.stdout + result.stderr).decode()
        plans = re.findall(r"^wpo-machine-forward (\d+) (\S+)(?: .*)?$", log, re.M)
        return binary, plans, log

    def profile(binary, mode, *, fallback=None, **settings):
        report = work / "work.json"
        sites = report.with_suffix(".json.sites.json")
        sites.unlink(missing_ok=True)
        result = run(binary, "--work-profile", report, mode, **settings)
        assert result.stdout == EXPECTED[mode], (binary.name, mode, settings, result.stdout)
        data = json.loads(sites.read_text())
        assert data["dropped"] == data["truncated"] == 0
        for caller in (CALLERS if mode != "gc" else CALLERS[:2]):
            rows = [row for row in data["sites"] if row["name"] == caller]
            # The VM still executes CLOSURE and accounts for the allocation
            # on every entry, including successful forwards.
            assert any(row["pc"] == 0 and row["dispatches"] for row in rows), (caller, rows)
            assert all(row["machine_hits"] == row["machine_misses"] == 0 for row in rows), rows
        # Work-site activity in the original children distinguishes fallback
        # from a successful forward without relying on machine-frame counters.
        if fallback is not None:
            entered = {row["name"] for row in data["sites"] if row["name"] in CHILDREN
                       and (row["dispatches"] or row["entries"])}
            assert entered == fallback, (mode, settings, entered)

    for mode, output in EXPECTED.items():
        assert run(COMPILER, "--no-jit", SOURCE, mode).stdout == output, mode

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


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="aot-forward-", dir=ROOT.parent) as folder:
        check(Path(folder))
