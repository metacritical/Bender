"""AI-authored source and image parity and two-profile/five-launch indexed-loop screen."""
import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import time

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"
SOURCE = ROOT / "bench/benchmarksgame/spectralnorm.ben"
FIXTURE = ROOT / "test/fixtures/direct-jit-indexed.ben"
DRIVER = ROOT / "bench/micro/desktop-jit/loop-profile.ben"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_LANES="0",
           BENDER_JIT_LOOPS="1", BENDER_JIT_INDEXED="1", BENDER_JIT_REPORT="1",
           BENDER_QUANTUM_REFILL="0", BENDER_SCHED_FAIRTICK="0")
REPORT = rb"^direct-indexed: entries=(\d+) iterations=(\d+)$"


def run(argv, **controls):
    start = time.perf_counter_ns()
    p = subprocess.run(argv, cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True,
                       timeout=100, env={**ENV, **controls})
    if p.returncode:
        raise ValueError(f"{argv} exited {p.returncode}: {p.stderr.decode(errors='replace')}")
    return p, (time.perf_counter_ns() - start) / 1e6


def counts(log):
    row = re.search(REPORT, log, re.M)
    return tuple(map(int, row.groups())) if row else None


def image_correctness(vm, work, want):
    def build(source, name):
        image = work / name
        run([vm, "build", source, "--dev", "--no-incremental", "-o", image],
            BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work / "cache"))
        return image

    fixture = build(FIXTURE, "captures")
    reports = {}
    for case in ("captured", "capture-changed", "capture-other-fiber"):
        oracle, _ = run([fixture], INDEXED_CASE=case, BENDER_JIT="off")
        hot, _ = run([fixture], INDEXED_CASE=case)
        assert counts(oracle.stderr) is None, oracle.stderr
        assert hot.stdout == oracle.stdout, (case, hot.stdout, oracle.stdout)
        reports[case] = counts(hot.stderr)
    assert reports["captured"] and all(reports["captured"]), reports
    assert reports["captured"] == reports["capture-changed"], reports
    assert reports["capture-other-fiber"] == (0, 0), reports

    image = build(SOURCE, "dev")
    oracle, _ = run([image, "100"], BENDER_JIT="off")
    assert oracle.stdout == want and counts(oracle.stderr) is None, oracle.stderr
    trained, _ = run([image, "100"], BENDER_JIT_TRAIN="1")
    observed = counts(trained.stderr)
    assert trained.stdout == want and observed and observed[1] > 300000, trained.stderr
    profiles = re.findall(rb"^jit-profile: (J1:[0-9a-f]{32}(?::[0-9a-f]+)+\.)$", trained.stderr, re.M)
    assert len(profiles) == 1, trained.stderr
    assert [r[:2] for r in profiles[0][:-1].split(b":")[2:]] == [b"03", b"03"], trained.stderr
    seeded, _ = run([image, "100"], BENDER_JIT_PROFILE=profiles[0].decode())
    observed = counts(seeded.stderr)
    assert seeded.stdout == want and observed and observed[1] > 300000, seeded.stderr
    assert re.findall(rb"^jit-seeded: entries=(\d+)$", seeded.stderr, re.M) == [
        str(observed[0]).encode()], seeded.stderr
    print("spectralnorm --dev seeded indexed entries, iterations:", observed)


def correctness(vm):
    for case in ("normal", "changed", "error", "bounds", "saved-pc", "quantum", "break", "profile", "short", "gc",
                 "captured"):
        checks = (dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1")
                  if case == "gc" else {})
        oracle, _ = run([vm, "--no-jit", FIXTURE], INDEXED_CASE=case, **checks)
        hot, _ = run([vm, FIXTURE], INDEXED_CASE=case, **checks)
        assert counts(oracle.stderr) is None, oracle.stderr
        assert hot.stdout == oracle.stdout, (case, hot.stdout, oracle.stdout)
        observed = counts(hot.stderr)
        if case in ("profile", "short", "bounds", "captured"):
            assert observed == (0, 0), hot.stderr
        else:
            assert observed and observed[1] > 0, (case, hot.stderr)
        print(case, observed)
    for env, want in (({"BENDER_JIT_INDEXED": "0"}, None),
                      ({"BENDER_JIT_LOOPS": "0"}, None),
                      ({"BENDER_NATIVE_FORCE_DEOPT": "1"}, (0, 0)),
                      ({"BENDER_NATIVE_S1A": "0"}, (0, 0))):
        p, _ = run([vm, FIXTURE], INDEXED_CASE="normal", **env)
        assert counts(p.stderr) == want, (env, p.stderr)
    want = (ROOT / "bench/benchmarksgame/expected/spectralnorm.100.out").read_bytes()
    p, _ = run([vm, SOURCE, "100"])
    assert p.stdout == want and counts(p.stderr)[1] > 300000, p.stderr
    assert b"auto-jit: compiled=2 " in p.stderr, p.stderr
    with TemporaryDirectory(prefix="bender-indexed-") as temporary:
        work = Path(temporary)
        image_correctness(vm, work, want)
        src = work / "game-bits.ben"
        src.write_text(SOURCE.read_text().split("(defn main ", 1)[0] + """
(def n 525)
(def data (array/new-filled n 0))
(for i 0 n (put data i (/ (- i 210) 17)))
(put data 511 -0.0)
(def out (array/new-filled n 0))
(each f [Au Atu]
  (f n data out)
  (each x out (printf "%a" x)))
""")
        oracle, _ = run([vm, "--no-jit", src])
        hot, _ = run([vm, src])
        assert len(oracle.stdout.splitlines()) == 1050 and hot.stdout == oracle.stdout
        assert counts(hot.stderr)[1] > 500000, hot.stderr
        aot = work / "aot"
        run([vm, "--aot", SOURCE, "--native", "--no-auto-pgo", "--native-telemetry",
             "--ldflags", "-DBENDER_JIT_LOOP_PROBE", "-o", aot], BENDER_TOOLS=str(ROOT / "tools"))
        found, _ = run([aot, "100"])
        assert found.stdout == want and counts(found.stderr) == (0, 0), found.stderr
        work_profile = work / "work.json"
        run([aot, "--work-profile", work_profile, "100"])
        names = {r["name"] for r in json.loads(work_profile.read_text())["top_native_ops"] if r["ops"] > 0}
        assert {"Au", "Atu"}.issubset(names), names


def screen(vm, out, n):
    out.mkdir(parents=True, exist_ok=False)
    args = [SOURCE, str(n)]
    oracle, _ = run([vm, "--no-jit", *args])
    warmups = []
    for i in range(1, 3):
        raw = out / f"profile-{i}.tsv"
        p, ms = run([vm, "--no-jit", DRIVER, *args],
                    LOOP_PROFILE_OUT=str(raw), BENDER_PROFILE_WEAK_FUNC="0")
        assert p.stdout == oracle.stdout
        hot = {}
        for line in raw.read_text().splitlines():
            fields = line.split("\t")
            if fields[0] == "edge" and fields[3] in ("Au", "Atu"):
                _, _, _, name, pc, target, observations, ops = fields
                if ops == "lt,jmpno,push2,ldc,call,call1,mul,add,addim,jmp":
                    hot[name] = (int(pc), int(target), int(observations))
        assert len(hot) == 2 and all(row[2] > 0 for row in hot.values()), hot
        warmups.append({"launch": i, "process_ms": ms, "edges": hot})
    coverage, _ = run([vm, *args])
    assert coverage.stdout == oracle.stdout and counts(coverage.stderr)[1] > 0, coverage.stderr
    (out / "coverage.txt").write_bytes(coverage.stderr)
    rows = {"no-jit": [], "indexed": []}
    for i in range(3, 6):
        order = list(rows) if i % 2 else list(reversed(rows))
        for label in order:
            usage = out / f"{label}-{i}.time"
            prefix = ["--no-jit"] if label == "no-jit" else []
            p, ms = run(["/usr/bin/time", "-l", "-o", usage, vm, *prefix, *args],
                        BENDER_JIT_REPORT="0")
            assert p.stdout == oracle.stdout
            match = re.search(r"^\s*(\d+)\s+instructions retired$", usage.read_text(), re.M)
            assert match, usage
            rows[label].append({"launch": i, "process_ms": ms, "instructions": int(match[1])})
    (out / "summary.json").write_text(json.dumps({
        "n": n, "warmups": warmups, "rows": rows, "answer": oracle.stdout.decode().strip(),
    }, indent=2) + "\n")
    for label, runs in rows.items():
        print(label, median(r["process_ms"] for r in runs), "ms;",
              median(r["instructions"] for r in runs), "instructions")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=VM)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--n", type=int, default=600)
    args = parser.parse_args()
    if not 100 <= args.n <= 3000:
        parser.error("use a workload size in [100, 3000]")
    correctness(args.vm.resolve())
    if args.out:
        screen(args.vm.resolve(), args.out.resolve(), args.n)
