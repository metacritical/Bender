"""AI-authored signed-vector strip qualification and paired Game timings."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bench"))
from wpo_spec_layout import AOT_FLAGS, FORCED, GAME, SIZES, WPO, checked_output, typed_source


def qualify(work, output):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")
    cli = ROOT / "build/bender"
    fixture = ROOT / "test/fixtures/wpo-s32-flow.ben"

    def run(*cmd, **settings):
        p = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if p.returncode:
            raise RuntimeError(f"{cmd}: {p.returncode}\n{p.stderr.decode(errors='replace')[-4000:]}")
        return p

    def build(source, exe, enabled, probe=False):
        flags = ["--native-telemetry", "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE"] if probe else []
        run(cli, "--aot", source, *AOT_FLAGS, *flags, "-o", exe,
            **WPO, BENDER_WPO_SPEC="1", BENDER_WPO_S32_FLOW=str(int(enabled)))
        code = (work / (exe.name + "-native/native.c")).read_text()
        assert ("int32_t nxls_raw_" in code) == enabled
        return code

    expected = run(cli, "--no-jit", fixture).stdout
    assert expected == b"s32 ok\n"
    pair = ["off", "on"]
    for name in pair:
        exe = work / name
        code = build(fixture, exe, name == "on", True)
        if name == "on":
            assert re.search(r"nxls_e0_\[.*\] = \(int32_t\)nxls_d\d+_l;", code)
            assert re.search(r"if \(\(uint64_t\)nxls_d\d+_l >= \(uint64_t\)nxls_n2_", code)
            assert "if ((double)nxls_si_ != nxls_sv_)" in code
            mapping = (work / "on-native/native-executors.txt").read_text().splitlines()
            stderr = run(exe).stderr
            for fn in ("gather!", "add-one!", "branch!", "chain"):
                ident = next(s.split()[0] for s in mapping if s.split()[1:] == [fn])
                assert re.search(rf"loop-strip-probe nxls_nx_{ident}_\d+ refused=\d+ exits=[1-9]", stderr.decode()), fn
        for opts in ({}, FORCED, {"BENDER_QUANTUM_REFILL": "0"}, {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **opts).stdout == expected
    print("PASS signed vector reads, stores, bounds, aliases, recovery and VM parity")
    if not output:
        return

    source = work / "typed.ben"
    source.write_text(typed_source("fannkuch", (GAME / "fannkuch.ben").read_text(), hinted=False))
    hashes = {}
    check, perf = SIZES["fannkuch"]
    small = (GAME / f"expected/fannkuch.{check}.out").read_bytes()
    expected = (GAME / f"expected/perf/fannkuch.{perf}.out").read_bytes()
    checked_output(run(cli, "--no-jit", source, str(check)), small)
    for name in pair:
        exe = work / ("game-" + name)
        code = build(source, exe, name == "on")
        hashes[name] = {"native": hashlib.sha256(code.encode()).hexdigest(),
                        "raw_reads": code.count("int32_t nxls_raw_"),
                        "store_checks": code.count("double nxls_sv_ = ")}
        for flags in ({}, FORCED):
            checked_output(run(exe, str(check), **flags), small, native=True)
        checked_output(run(exe, str(perf)), expected, native=True)

    def sample(name):
        start = time.perf_counter_ns()
        result = run(work / ("game-" + name), str(perf))
        elapsed = time.perf_counter_ns() - start
        checked_output(result, expected, native=True)
        return elapsed / 1e6

    blocks = [{arm: sample(arm) for arm in (pair if i % 2 == 0 else pair[::-1])} for i in range(10)]
    report = dict(revision=run("git", "rev-parse", "HEAD").stdout.decode().strip(),
                  platform=platform.platform(), workload="typed-inferred Fannkuch", n=perf,
                  source=hashlib.sha256(source.read_bytes()).hexdigest(), hashes=hashes, blocks_ms=blocks,
                  median_ms={arm: statistics.median(b[arm] for b in blocks) for arm in pair},
                  wins=sum(b["on"] < b["off"] for b in blocks))
    print(json.dumps(report, indent=2))
    with open(output, "x") as dest:
        json.dump(report, dest, indent=2)
        dest.write("\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", metavar="NEW_REPORT.json")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.out)
