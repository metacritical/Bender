"""AI-authored signed and double vector strip qualification and paired Game timings."""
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


def live_double(run, fixture, work, name, code):
    directory = work / (name + "-native")
    ids = dict(row.split(" ", 1)[::-1] for row in
               (directory / "native-executors.txt").read_text().splitlines())
    ident = ids["touch!"]
    strip, = re.findall(rf"int32_t (nxls_nx_{ident}_\d+)\(", code)
    if name == "on":
        fast = code.split("int32_t " + strip + "(")[1].split("#undef NXLS_RETURN")[0]
        generic = code.split("int32_t " + strip + "_g(")[1].split("#undef NXLS_RETURN")[0]
        assert fast.rindex("nxls_inrange_(") < fast.index("->foreign_nan || !nxls_tv0_->block")
        assert "nxls_ld_f64_(" not in fast and "= nxls_e0_[" in fast
        assert "nxls_ld_f64_(nxls_e0_" in generic and "->foreign_nan" not in generic
    binary = work / ("probe-" + name)
    run("cc", "-std=c99", "-O3", "-ffp-contract=off", "-UNDEBUG",
        "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
        "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", directory,
        f"-DCODE=nx_{ident}_code", f"-DCOUNTERS={strip}_spec_probe_", f"-DSTRIP={strip}_probe_",
        f"-DFAST={int(name == 'on')}", "test/wpo-f64-live.c", "build/libbender.a",
        "-lm", "-lpthread", "-ldl", "-o", binary)
    source = fixture.read_text()
    definition = source[source.index("(defn touch!"):source.index("(s/fdef touch!")]
    print(name, run(binary, definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())


def qualify(work, output, f64):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")
    cli = ROOT / "build/bender"
    kind = "f64" if f64 else "s32"
    fixture = ROOT / f"test/fixtures/wpo-{kind}-flow.ben"
    switch = f"BENDER_WPO_{kind.upper()}_FLOW"
    marker = "->foreign_nan || !" if f64 else "int32_t nxls_raw_"

    def run(*cmd, **settings):
        p = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if p.returncode:
            raise RuntimeError(f"{cmd}: {p.returncode}\n{p.stderr.decode(errors='replace')[-4000:]}")
        return p

    def build(source, exe, enabled, probe=False):
        flags = ["--native-telemetry", "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE"] if probe else []
        run(cli, "--aot", source, *AOT_FLAGS, *flags, "-o", exe,
            **WPO, BENDER_WPO_SPEC="1", **{switch: str(int(enabled))})
        code = (work / (exe.name + "-native/native.c")).read_text()
        assert (marker in code) == enabled
        return code

    expected = run(cli, "--no-jit", fixture).stdout
    assert expected.endswith(f"{kind} ok\n".encode())
    pair = ["off", "on"]
    for name in pair:
        exe = work / name
        code = build(fixture, exe, name == "on", True)
        if f64:
            live_double(run, fixture, work, name, code)
        if f64 and name == "on":
            assert re.search(r"double nxls_rv_ = nxls_e1_\[", code)
            assert "nxls_ld_f64_(nxls_e1_" in code
            mapping = (work / "on-native/native-executors.txt").read_text().splitlines()
            ident = next(s.split()[0] for s in mapping if s.split()[1:] == ["reverse-copy!"])
            stderr = run(exe).stderr.decode()
            assert re.search(rf"loop-strip-spec-probe nxls_nx_{ident}_\d+ active=[1-9]\d* "
                             r"range-refused=0 generic-active=[1-9]", stderr), stderr
        elif name == "on":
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
    print(f"PASS {kind} vector reads, stores, bounds, aliases, recovery and VM parity")
    if not output:
        return

    source = work / "typed.ben"
    game = "nbody" if f64 else "fannkuch"
    source.write_text(typed_source(game, (GAME / f"{game}.ben").read_text(), hinted=False))
    hashes = {}
    check, perf = SIZES[game]
    small = (GAME / f"expected/{game}.{check}.out").read_bytes()
    expected = (GAME / f"expected/perf/{game}.{perf}.out").read_bytes()
    checked_output(run(cli, "--no-jit", source, str(check)), small)
    for name in pair:
        exe = work / ("game-" + name)
        code = build(source, exe, name == "on")
        counts = ({"entry_checks": code.count(marker),
                   "checked_reads": code.count("nxls_ld_f64_(nxls_e")} if f64 else
                  {"raw_reads": code.count(marker), "store_checks": code.count("double nxls_sv_ = ")})
        hashes[name] = {"native": hashlib.sha256(code.encode()).hexdigest(), **counts}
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
                  compiler=run(cli, "-v").stdout.decode().strip(), switch=switch,
                  platform=platform.platform(), workload="typed-inferred " + game.title(), n=perf,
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
    parser.add_argument("--f64", action="store_true")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.out, args.f64)
