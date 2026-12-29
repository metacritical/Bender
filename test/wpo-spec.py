"""AI-authored linked differential test and isolated Spec WPO measurement."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-spec.ben"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(work, measure):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*cmd, **settings):
        p = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if p.returncode:
            raise RuntimeError(f"{cmd}: {p.returncode}\n{p.stderr.decode(errors='replace')[-4000:]}")
        return p

    expected = run(CLI, "--no-jit", SOURCE).stdout
    assert expected == b"200000 200000\nfallback ok\n"
    # The lazy collector must not perturb an ordinary application.
    baseline = ROOT / "test/suite-wpo-bounds.ben"
    controls = []
    for switch in ("0", "1"):
        path = work / ("plain-" + switch)
        run(CLI, "build", baseline, "--wpo", "--no-pgo", "--no-jit", "-o", path,
            BENDER_WPO_SPEC=switch)
        controls.append((digest(work / (path.name + "-native/native.c")), run(path).stdout))
    assert controls[0] == controls[1], "unannotated program changed"
    hashes = {}
    for name in ("off", "on", "no-hoist", "probe"):
        exe = work / name
        if name == "probe":
            p = run(CLI, "--aot", SOURCE, "--native", "--no-auto-pgo", "--no-jit",
                    "--native-telemetry", "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
                    "-o", exe, BENDER_WPO_SPEC="1", BENDER_WPO_NOTES="1", BENDER_WPO_TVEC_BOUNDS="1")
            assert b"wpo-spec candidate bump param=0 :f64-array" in p.stderr
        else:
            flags = {"off": {"BENDER_WPO_SPEC": "0"}, "no-hoist": {"BENDER_WPO_TVEC_BOUNDS": "0"}}.get(name, {})
            run(CLI, "build", SOURCE, "--wpo", "--no-pgo", "--no-jit", "-o", exe, **flags)
        native = work / (name + "-native") / "native.c"
        code = native.read_text()
        hashes[name] = {"exe": digest(exe), "generated": digest(native)}
        for text in ("nxls_tv_(s[0], TV_F64)", "nxls_n0_ > INT32_MAX) NXLS_RETURN(-1);",
                     "nxls_inrange_(nxls_d1_, 0.0, 3.0, 0"):
            assert (text in code) == (name != "off"), (name, text)
        for text in ("nxls_n0_ <= 3", "nxls_ld_f64_(nxls_e0_, nxls_d1_l)", "nxls_e0_[nxls_d1_l] = "):
            assert (text in code) == (name in ("on", "probe")), (name, text)
        result = run(exe)
        assert result.stdout == expected
        for switches in ({"BENDER_NATIVE_FORCE_DEOPT": "1"}, {"BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **switches).stdout == expected
        if name == "probe":
            counters = re.search(rb"loop-strip-spec-probe (\S+) active=(\d+) range-refused=([1-9]\d*) generic-active=(\d+)",
                                 result.stderr)
            assert counters and all(int(n) > 0 for n in counters.groups()[1:]), result.stderr
            assert re.search(rb"loop-strip-probe " + counters[1] + rb" refused=[1-9]\d* exits=[1-9]", result.stderr)
            print(counters[0].decode())
    print("PASS Spec WPO: public build, guards, execution, fallback, heap checks and VM parity")
    if not measure:
        return
    # Process time includes identical module/contract initialization in both arms.
    n = 10000000
    def sample(name):
        start = time.perf_counter_ns()
        stdout = run(work / name, str(n)).stdout
        elapsed = time.perf_counter_ns() - start
        assert stdout == f"{n} {n}\n".encode(), stdout
        return elapsed / 1e6

    pair = ["off", "on"]
    for arm in pair:
        sample(arm)
    blocks = [{arm: sample(arm) for arm in (pair if i % 2 == 0 else pair[::-1])} for i in range(8)]
    report = dict(revision=run("git", "rev-parse", "HEAD").stdout.decode().strip(),
                  platform=platform.platform(), compiler=digest(CLI), fixture=digest(SOURCE),
                  hashes=hashes, iterations=n, probe=counters[0].decode(), blocks_ms=blocks,
                  median_ms={arm: statistics.median(b[arm] for b in blocks) for arm in pair},
                  wins=sum(b["on"] < b["off"] for b in blocks))
    print(json.dumps(report, indent=2))
    if measure != "-":
        with open(measure, "x") as dest:
            json.dump(report, dest, indent=2)
            dest.write("\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--measure", nargs="?", const="-", metavar="NEW_REPORT.json")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory), args.measure)
