"""AI-authored linked Stage 1 AOT recovery regression.

Requires Clang and a native-executors build on a supported binary64 NaN-boxing
host. Run with `python3 -B test/wpo-aot-live.py`; WPO_MACHINE_BUILD and
BENDER_TOOLS may override the build and tools directories for qualification.
"""
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-aot-machine.ben"


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(TOOLS), BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_AOT_RECOVERY="1",
               BENDER_JIT="off", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0",
               XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv):
        result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result.stdout

    run(BUILD / "bender", "build", SOURCE, "--production", "--no-pgo", "--no-jit",
        "--no-incremental", "-o", work / "app")
    generated = work / "app-native"
    manifest = dict(line.split(" ", 1)[::-1] for line in
                    (generated / "native-executors.txt").read_text().splitlines())
    defines = []
    for name, prefix in (("exchange", "EXCHANGE"), ("divide-down", "DIVIDE")):
        ident = int(manifest[name])
        defines.extend((f"-D{prefix}_CODE=nx_{ident}_code", f"-D{prefix}_BODY=nx_machine_{ident}"))
    probe = work / "probe"
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))
    run("clang", "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off", "-UNDEBUG",
        "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
        "-iquote", ROOT / "src/core", "-I", generated, *defines,
        ROOT / "test/wpo-aot-live.c", BUILD / "libbender.a", *libs, "-o", probe)
    print(run(probe).decode().strip())

    # A real scheduler turn also tests the VM's reserved next-frame header,
    # attachment, interrupt delivery, parked GC roots and resumed jump.
    env.update(BENDER_TIMESLICE="1", BENDER_WPO_SITES="1",
               BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1", BENDER_NUM_THREADS="1")
    fixture = ROOT / "test/fixtures/wpo-aot-live.ben"
    exe = work / "fibers"
    report = work / "work.json"
    expected = run(BUILD / "bender", "--no-jit", fixture)
    run(BUILD / "bender", "build", fixture, "--production", "--no-pgo", "--no-jit",
        "--no-incremental", "-o", exe)
    for force in ("0", "1"):
        env["BENDER_NATIVE_FORCE_DEOPT"] = force
        actual = run(exe, "--work-profile", report)
        assert actual == expected, (force, actual, expected)
        data = json.loads((work / "work.json.sites.json").read_text())
        assert not data["dropped"] and not data["truncated"]
        stops = [r for r in data["sites"] if r["machine_recoveries"]]
        if force == "0":
            assert len(stops) == 1, stops
            row = stops[0]
            assert row["name"] == "rotate" and row["op"] == "JOP_JUMP", row
            assert 0 < row["machine_recoveries"] <= row["interrupts"], row
            print("AOT scheduled recovery:", row["machine_recoveries"], "at PC", row["pc"])
        else:
            assert not stops and not any(r["machine_hits"] for r in data["sites"])


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="aot-live-", dir=ROOT.parent) as folder:
        check(Path(folder))
