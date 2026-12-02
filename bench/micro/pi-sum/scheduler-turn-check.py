"""AI-authored correctness checks for scratch scheduler driver builds, outside timing panels."""
import argparse
import filecmp
import json
from pathlib import Path
import re
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
screen = runpy.run_path(str(HERE / "scheduler-turn-screen.py"))
pi = screen["pi"]

def summary(text):
    matches = re.findall(r"^Finished suite [^\n]*? - (\d+) of (\d+) tests passed .*?$", text, re.M)
    if len(matches) != 1 or matches[0][0] != matches[0][1]:
        raise ValueError(f"incomplete suite: {text[-1000:]}")
    return f"{matches[0][0]}/{matches[0][1]} passed"


def run(old, peer, root):
    out = root / "correctness"
    out.mkdir()
    env = dict(pi["env"](), PI_FUSE_TURN="1", BENDER_AOT_TEST_ROOT=str(out), XDG_CACHE_HOME=str(out / "cache"))
    (out / "cache").mkdir()
    receipt = {}

    def compile_(cmd):
        subprocess.run(["cc", *cmd], cwd=pi["REPO"], check=True)

    obj = root / "switch.o"
    host = out / "host"
    compile_(["-O2", "-Isrc/include", "-Isrc/core", "-Isrc/conf", "-DBENDER_NATIVE_EXECUTORS",
              HERE / "scheduler-host-check.c", obj, "-lm", "-lpthread", "-ldl", "-o", host])
    receipt["host"] = subprocess.check_output([host], env=env, text=True, timeout=10).strip()
    shell = out / "bender"
    compile_(["-O2", "-rdynamic", "-std=c99", "-Isrc/include", "-Isrc/conf", "-DBENDER_NATIVE_EXECUTORS",
              "build/c/shell.c", obj, "-lm", "-lpthread", "-ldl", "-o", shell])
    for test in ("suite-quantum", "suite-sched-fairness", "suite-interrupt", "suite-p2-runnext-fair"):
        p = subprocess.run([shell, f"test/{test}.ben"], cwd=pi["REPO"], env=env,
                           text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100)
        (out / (test + ".log")).write_text(p.stdout)
        p.check_returncode()
        receipt[test] = summary(p.stdout)
    verify_images(old, peer, root, out, env, receipt)


def verify_images(old, peer, root, out, env, receipt):
    def compile_(cmd):
        subprocess.run(["cc", *cmd], cwd=pi["REPO"], check=True)

    obj = root / "switch.o"
    base = ["-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
            "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include"]
    binary = out / "peer"
    compile_([*base, str(peer) + ".c", str(peer) + "-native/native.c", obj, "-lm", "-lpthread", "-o", binary])
    rows = subprocess.check_output([binary], env=env, text=True, timeout=30).splitlines()
    assert len(rows) == 8 and all(l.split()[:2] == ["peer", pi["EXPECTED"]] for l in rows)
    receipt["peer"] = rows

    # Same binary in both modes. Instrument all pi parks, not just a sample.
    src = (root / "fused.c").read_text()
    once = screen["once"]
    site = "static int pi_fuse_turn;" if "static int pi_fuse_turn;" in src else "#ifdef PI_COUNT_TURNS\nstatic BENDER_THREAD_LOCAL uint64_t pi_turn_restarts;"
    src = once(src, site, '#include "scheduler-turn-trace.h"\n' + site)
    site = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    copies = 2 if ('__TEXT,__sched_trial' in src or 'static void pi_root_driver(void);' in src) else 1
    if src.count(site) != copies:
        raise ValueError("unexpected number of scheduler resume sites")
    src = src.replace(site, site + "\npi_trace_park(task.fiber, sig);")
    unit = out / "trace.c"
    unit.write_text(src)
    obj = out / "trace.o"
    compile_(["-O2", "-std=c99", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
              "-Isrc/include", "-Isrc/conf", "-I", HERE, "-c", unit, "-o", obj])
    binary = out / "trace"
    compile_([*base, str(old) + ".c", str(old) + "-native/native.c", obj, "-lm", "-lpthread", "-o", binary])
    receipt["trace"] = {}
    for arm in ("bounce", "fuse"):
        dest = out / (arm + ".bin")
        e = dict(env, PI_TRACE_FILE=str(dest))
        if arm == "bounce":
            e.pop("PI_FUSE_TURN")
        rows = subprocess.check_output([binary], env=e, text=True, timeout=60).splitlines()
        assert len(rows) == 7 and all(l.split()[:2] == ["pi", pi["EXPECTED"]] for l in rows)
        receipt["trace"][arm] = dict(bytes=dest.stat().st_size, sha256=pi["digest"](dest))
    assert receipt["trace"]["fuse"]["bytes"] > 1000000 and filecmp.cmp(out / "bounce.bin", out / "fuse.bin", shallow=False)
    (out / "checks.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps(receipt, indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("previous", type=Path)
    p.add_argument("peer", type=Path, help="previously built native peer check with adjacent generated C")
    p.add_argument("scratch", type=Path)
    a = p.parse_args()
    run(a.previous.resolve(), a.peer.resolve(), a.scratch.resolve())
