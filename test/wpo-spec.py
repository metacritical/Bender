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
RESULT_SOURCE = ROOT / "test/fixtures/wpo-spec-result.ben"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_results(run, work, output=None, variants=False):
    # One linked consumer must handle both the candidate's layout and other
    # live results, without screening the producer's return value at the call.
    layouts = ("f64", "f32", "array")
    expected = {layout: run(CLI, "--no-jit", RESULT_SOURCE, layout, BENDER_NATIVE_EXECUTORS="0").stdout
                for layout in layouts}
    assert all(value == b"200000 200000\n" for value in expected.values())
    probes = {}
    counts_by_layout = {}
    # Match public --wpo --no-pgo selection for the separate probe binaries.
    flags = {f"BENDER_WPO_{name}": "1" for name in
             ("TVEC_BOUNDS", "NEST", "DIRECT", "STATE", "UNBOXED", "RECURSIVE", "SCALAR", "PGO")}
    for arm in ("off", "on", "strip-off"):
        enabled = variants or arm != "off"
        alternate = variants and arm != "off"
        exe = work / ("result-" + arm)
        ldflags = "-DBENDER_NATIVE_LOOP_STRIP_PROBE"
        if arm == "strip-off":
            ldflags += " -DBENDER_NATIVE_LOOP_STRIPS=0"
        built = run(CLI, "--aot", RESULT_SOURCE, "--native", "--no-auto-pgo", "--no-jit",
                    "--native-telemetry", "--ldflags", ldflags,
                    "-o", exe, BENDER_WPO_SPEC=str(int(enabled)), BENDER_WPO_NOTES="1",
                    BENDER_WPO_VECTOR_VARIANTS=str(int(alternate)), **flags)
        note = b"wpo-spec candidate make-result ret=:f64-array requires live strip guard"
        assert (note in built.stderr) == enabled
        directory = work / (exe.name + "-native")
        code = (directory / "native.c").read_text()
        probes[arm] = digest(directory / "native.c")
        mapping = (directory / "native-executors.txt").read_text().splitlines()
        ident, = (row.split()[0] for row in mapping if row.split()[1:] == ["update-result"])
        strips = re.findall(rf"int32_t (nxls_nx_{ident}_\d+)\(", code)
        guarded = []
        for strip in strips:
            body = code.split(f"int32_t {strip}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
            if re.search(r"BenderTVec \*(nxls_tv\d+_) = nxls_tv_\(s\[\d+\], TV_F64\);\n"
                         r"if \(!\1\) NXLS_RETURN\(-1\);", body):
                guarded.append(strip)
        assert len(guarded) == int(enabled)
        assert ("_alternate(" in code) == alternate
        # Match normal runs against a build with strips compiled out and
        # runtime inline deopts forced. Other native frame code can still run.
        fallback = {"BENDER_NATIVE_FORCE_DEOPT": "1", "BENDER_NATIVE_NO_CONTINUATION": "1"}
        for layout in layouts:
            result = run(exe, layout, **(fallback if arm == "strip-off" else {}))
            assert result.stdout == expected[layout]
            if arm == "strip-off":
                assert b"loop-strip-probe " not in result.stderr, result.stderr
            elif enabled:
                suffix = {"f32": "_alternate", "array": "_ordinary"}.get(layout, "") if alternate else ""
                name = guarded[0] + suffix
                counts = re.search(rb"loop-strip-probe " + name.encode() + rb" refused=(\d+) exits=(\d+)",
                                    result.stderr)
                assert counts, result.stderr
                refused, exits = map(int, counts.groups())
                assert (exits > 0 if alternate or layout == "f64" else refused > 0 and exits == 0), result.stderr
                if alternate:
                    for other in ("", "_alternate", "_ordinary"):
                        if other != suffix:
                            assert f"loop-strip-probe {guarded[0]}{other} refused=0 exits=0 interrupts=0".encode() in result.stderr
                if arm == "on":
                    counts_by_layout[layout] = dict(refused=refused, exits=exits, strip=name)
    print("PASS Spec WPO results: caller strip hits, live kind refusals, and strip-off/forced-deopt VM parity")
    if output:
        measure_results(run, work, output, probes, counts_by_layout, variants)


def measure_results(run, work, output, probes, counters, variants):
    """Time matching and mismatched results on the same uninstrumented images."""
    rev = run("git", "rev-parse", "HEAD").stdout.decode().strip()
    version = run(CLI, "-v").stdout.decode().strip()
    assert version.endswith("-" + run("git", "log", "-1", "--format=%h").stdout.decode().strip())
    assert not run("git", "status", "--porcelain").stdout
    n = 2_000_000
    expected = f"{n} {n}\n".encode()
    arms = ("off", "on")
    builds = {}
    for i, arm in enumerate(arms):
        path = work / arm
        run(CLI, "build", RESULT_SOURCE, "--wpo", "--no-pgo", "--no-jit", "--no-incremental",
            "-o", path, BENDER_WPO_SPEC="1" if variants else str(i),
            BENDER_WPO_VECTOR_VARIANTS=str(i) if variants else "0")
        code = digest(work / (arm + "-native") / "native.c")
        assert code == probes[arm], (arm, code, probes[arm])
        builds[arm] = dict(binary=digest(path), native=code)
    assert probes["off"] != probes["on"]

    def sample(arm, layout):
        start = time.perf_counter_ns()
        result = run(work / arm, layout, str(n))
        elapsed = (time.perf_counter_ns() - start) / 1e6
        assert result.stdout == expected and b"loop-strip-probe " not in result.stderr, result
        return elapsed

    panels = {}
    for layout in counters:
        assert run(CLI, "--no-jit", RESULT_SOURCE, layout, str(n)).stdout == expected
        for arm in arms:
            sample(arm, layout)
        blocks = [{arm: sample(arm, layout) for arm in (arms[::-1] if i % 2 else arms)}
                  for i in range(8)]
        medians = {arm: statistics.median(b[arm] for b in blocks) for arm in arms}
        wins = sum(b["on"] < b["off"] for b in blocks)
        panels[layout] = dict(blocks_ms=blocks, median_ms=medians, wins=wins)
        print("Spec result", layout, medians, "wins", wins, flush=True)
    report = dict(revision=rev, compiler=version, sha256=digest(CLI), iterations=n,
                  fixture=digest(RESULT_SOURCE), builds=builds, check_size=200000,
                  probes=counters, panels=panels, variants=variants)
    with output.open("x") as dest:
        json.dump(report, dest, indent=2)
        dest.write("\n")


def live_layouts(run, source, work):
    exe = work / "interrupt"
    run(CLI, "--aot", source, "--native", "--no-auto-pgo", "--no-jit", "--native-telemetry",
        "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe,
        BENDER_WPO_VECTOR_VARIANTS="1", BENDER_WPO_VECTOR_INDEX="1")
    native = work / "interrupt-native"
    mapping = (native / "native-executors.txt").read_text().splitlines()
    ident, = (r.split()[0] for r in mapping if r.split()[1:] == ["bump!"])
    code = (native / "native.c").read_text()
    strip, = re.findall(rf"int32_t (nxls_nx_{ident}_\d+)\(", code)
    assert strip + "_ordinary_b(" not in code
    binary = work / "park"
    run("cc", "-std=c99", "-O3", "-ffp-contract=off", "-fno-fast-math", "-UNDEBUG",
        "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
        "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", native,
        f"-DCODE=nx_{ident}_code", f"-DFLOAT={strip}_probe_", f"-DDOUBLE={strip}_alternate_probe_",
        f"-DARRAY={strip}_ordinary_probe_", "test/wpo-vector-variants-live.c", "build/libbender.a",
        "-lm", "-lpthread", "-ldl", "-o", binary)
    definition = source.read_text().split("(each v", 1)[0]
    print(run(binary, definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())


def check(work, measure, results, variants):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*cmd, **settings):
        p = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if p.returncode:
            raise RuntimeError(f"{cmd}: {p.returncode}\n{p.stderr.decode(errors='replace')[-4000:]}")
        return p

    if variants:
        source = ROOT / "test/fixtures/wpo-vector-variants.ben"
        expected = run(CLI, "--no-jit", source, BENDER_NATIVE_EXECUTORS="0").stdout
        assert expected == b"alternating layouts ok\n"
        live_layouts(run, source, work)
        for mode in ("--wpo", "--no-wpo"):
            exe = work / ("mixed" + mode)
            run(CLI, "build", source, mode, "--no-pgo", "--no-jit", "-o", exe,
                BENDER_WPO_VECTOR_VARIANTS="1", BENDER_WPO_VECTOR_INDEX="1")
            code = (work / (exe.name + "-native/native.c")).read_text()
            assert ("_alternate(" in code) == (mode == "--wpo")
            for settings in ({}, {"BENDER_QUANTUM_REFILL": "0"}, {"BENDER_NATIVE_FORCE_DEOPT": "1"},
                             {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
                assert run(exe, **settings).stdout == expected
        return check_results(run, work, results, True)
    if results:
        return check_results(run, work, results)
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
    check_results(run, work)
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
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--measure", nargs="?", const="-", metavar="NEW_REPORT.json")
    group.add_argument("--results", type=Path, metavar="NEW_REPORT.json")
    parser.add_argument("--variants", action="store_true", help="compare alternate layouts with Spec on")
    args = parser.parse_args()
    if args.measure and args.variants:
        parser.error("use --results for variant timings")
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory), args.measure, args.results, args.variants)
