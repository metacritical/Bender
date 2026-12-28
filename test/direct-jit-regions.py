"""AI-authored source checks and matched timing for the direct loop regions."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "build/bender"
GAME = ROOT / "bench/benchmarksgame"
MICRO = ROOT / "bench/micro"
SIEVE = MICRO / "extended/nsieve"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_NO_PROFILE="1", BENDER_LANES="0", BENDER_NUM_THREADS="1")
REPORT = rb"^direct-%s: entries=(\d+) iterations=(\d+)$"
MICRO_BODY = """
(when (os/getenv "PROFILE_REGIONS") (debug/profile-start))
(assert (= (pisum) 1.6448340718480652))
(assert (= (mandelperf) 14791))
(assert (deep= (matmul! @[0 0 0 0] @[1 2 3 4] @[5 6 7 8] 2) @[19 22 43 50]))
(defn check-mandel [] (assert (= (mandelperf) 14791)))
(defn check-matrix []
  (def c (array/new-filled 1024 0))
  (matmul! c (array/new-filled 1024 1) (array/new-filled 1024 2) 32)
  (assert (all |(= $ 64) c)))
(check-mandel)
(check-matrix)
(when (os/getenv "BREAK_REGIONS")
  (def compare-pc (find-index |(= ($ 0) 'gtim) ((disasm mandel) :bytecode)))
  (assert compare-pc)
  (def escape-pc (+ compare-pc 2))
  (debug/fbreak mandel escape-pc)
  (def f (fiber/new (fn [] (mandel 1 0)) :d))
  (resume f)
  (assert (= (fiber/status f) :debug))
  (assert (= (get-in (debug/stack f) [0 :pc]) escape-pc))
  (debug/unfbreak mandel escape-pc)
  (assert (= (resume f) 2)))
(if-let [mode (os/getenv "TIME_REGIONS")]
  (do
    (def workload (if (= mode "mandel") check-mandel check-matrix))
    (repeat 5
      (def start (os/clock :monotonic))
      (repeat 8 (workload))
      (printf "warm %.9f" (* 125 (- (os/clock :monotonic) start)))))
  (print "ok"))
(os/exit 0)
"""


def run(vm, src, args, *, hard=False, enabled=True, timing=None, **env):
    cmd = [vm, *(["--no-jit"] if hard else []), src, *args]
    if timing:
        cmd = ["/usr/bin/time", "-l", "-o", timing, *cmd]
    return subprocess.run(cmd, cwd=ROOT, env={**ENV, "BENDER_JIT_LOOPS": str(int(enabled)),
                          "BENDER_JIT_REPORT": "0" if timing else "1", **env},
                          stdin=subprocess.DEVNULL, capture_output=True, check=True, timeout=120)


def verify(src, args, oracle, kinds, **env):
    p = run(VM, src, args, **env)
    off = run(VM, src, args, hard=True, **env)
    assert p.stdout == off.stdout == oracle, (src, p.stdout[:100], off.stdout[:100])
    assert b"direct-" not in off.stderr, off.stderr
    for kind in kinds:
        row = re.search(REPORT % kind.encode(), p.stderr, re.M)
        assert row and all(int(n) > 0 for n in row.groups()), p.stderr
        print(src.name, row[0].decode())


def correctness(micro):
    verify(ROOT / "test/fixtures/direct-jit-loop-spills.ben", [], b"2310\n", ["scalar"])
    verify(ROOT / "test/fixtures/direct-jit-descending.ben", [], b"2088\n", ["scalar"])
    verify(ROOT / "test/fixtures/direct-jit-counted-spills.ben", [], b"19187\n", ["counted"])
    verify(micro, [], b"ok\n", ["counted", "scalar", "fill"])
    verify(micro, [], b"ok\n", ["scalar"], BREAK_REGIONS="1")
    verify(GAME / "mandelbrot.ben", ["200"],
           (GAME / "expected/mandelbrot.200.out").read_bytes(), ["scalar"])
    verify(SIEVE / "bender/nsieve.ben", ["4"],
           (SIEVE / "expected/4_out").read_bytes(), ["fill"])
    verify(ROOT / "test/fixtures/direct-jit-fill-error.ben", [], b"fill pc 5\n", ["fill"])
    for mode in ("BENDER_NATIVE_FORCE_DEOPT", "PROFILE_REGIONS"):
        p = run(VM, micro, [], **{mode: "1"})
        assert p.stdout == b"ok\n"
        for kind in (b"counted", b"scalar", b"fill"):
            row = re.search(REPORT % kind, p.stderr, re.M)
            assert row and row.groups() == (b"0", b"0"), p.stderr


def screen(out, pairs, micro, base):
    out.mkdir(parents=True, exist_ok=False)
    labels = ("instructions retired", "maximum resident set size")
    workloads = [
        ("micro-mandel", micro, [], {"TIME_REGIONS": "mandel"}),
        ("micro-matrix-loop", micro, [], {"TIME_REGIONS": "matrix"}),
        ("game-mandelbrot", GAME / "mandelbrot.ben", ["1000"], {}),
        ("extended-nsieve", SIEVE / "bender/nsieve.ben", ["7"], {}),
    ]
    results = {}
    for name, src, args, env in workloads:
        oracle = run(VM, src, args, hard=True, **env).stdout
        rows = []
        arms = [("off", VM, False), ("pilot", base, True), ("candidate", VM, True)]
        for i in range(pairs):
            row = {}
            for label, vm, enabled in arms[i % 3:] + arms[:i % 3]:
                log = out / f"{name}-{i}-{label}.time"
                p = run(vm, src, args, enabled=enabled, timing=log, **env)
                timed = log.read_text()
                data = {key: int(re.search(rf"^\s*(\d+)\s+{key}\s*$", timed, re.M)[1])
                        for key in labels}
                data["process_ms"] = 1000 * float(re.search(r"^\s*([\d.]+)\s+real", timed)[1])
                if env:
                    pattern = rb"^warm ([\d.]+)$"
                    data["warm_ms"] = list(map(float, re.findall(pattern, p.stdout, re.M)))
                    assert len(data["warm_ms"]) == 5
                    assert re.sub(pattern, b"warm", p.stdout, flags=re.M) == re.sub(
                        pattern, b"warm", oracle, flags=re.M)
                else:
                    assert p.stdout == oracle, (name, label)
                row[label] = data
            rows.append(row)
        medians = {label: {k: median(median(r[label][k]) if isinstance(r[label][k], list)
                                     else r[label][k] for r in rows) for k in rows[0][label]}
                   for label, _, _ in arms}
        results[name] = dict(rows=rows, medians=medians, args=args)
        print(name, medians, flush=True)
    (out / "screen.json").write_text(json.dumps({
        "binaries": {"candidate": sha256(VM.read_bytes()).hexdigest(),
                     "pilot": sha256(base.read_bytes()).hexdigest()},
        "workloads": results
    }, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--base", type=Path)
    parser.add_argument("--pairs", type=int, default=0)
    args = parser.parse_args()
    if args.pairs and (args.pairs < 3 or not args.out or not args.base):
        parser.error("--pairs requires at least three blocks, --out, and --base")
    with tempfile.TemporaryDirectory(prefix="bender-jit-regions-") as temp:
        source = MICRO / "upstream/bender/perf.ben"
        micro = Path(temp) / "micro.ben"
        micro.write_text(source.read_text().split("\n(main)")[0] + MICRO_BODY)
        correctness(micro)
        if args.pairs:
            screen(args.out.resolve(), args.pairs, micro, args.base.resolve())
