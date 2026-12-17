"""AI-authored stock pi-sum correctness and timing for the direct loop pilot."""
import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import tempfile

from run import EXPECTED, VM, extract

ANSWER = float(EXPECTED).hex()
DRIVER = """
(def expected 1.6448340718480652)
(defn checked []
  (def actual (pisum))
  (assert (= actual expected))
  actual)
(cond
  (os/getenv "CHECK_PROFILE")
  (do
    (debug/profile-start)
    (checked)
    (def profile (debug/profile-stop))
    (def code ((disasm pisum) :bytecode))
    (def pc (find-index (fn [op] (and (= (op 0) 'jmp) (= (op 1) -7))) code))
    (assert pc)
    (var backedges 0)
    (eachk key profile
      (def row (get profile key))
      (when (= pisum (row :func))
        (set backedges ((row :edges) (+ (* 2 pc) 1)))))
    (assert (> backedges 0))
    (printf "backedge PC %d: %d observations" pc backedges))
  (os/getenv "CHECK_QUANTUM")
  (do
    (ev/timeslice true)
    (def done (ev/chan 2))
    (ev/go (fn [] (ev/give done (checked))))
    (ev/go (fn [] (ev/give done (checked))))
    (printf "%a %a" (ev/take done) (ev/take done)))
  (os/getenv "CHECK_ONLY") (printf "%a" (checked))
  (do
    (checked)
    (repeat 5
      (def begin (os/clock :monotonic))
      (def value (checked))
      (printf "%a %.6f" value (* 1000 (- (os/clock :monotonic) begin))))))
"""


def run(source, enabled, *, hard=False, check=None, timing=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT_LOOPS=str(int(enabled)),
               BENDER_JIT_REPORT="0" if timing else "1", BENDER_QUANTUM_REFILL="0",
               BENDER_SCHED_FAIRTICK="0")
    if check:
        env[check] = "1"
    cmd = [VM, *(["--no-jit"] if hard else []), source]
    if timing:
        cmd = ["/usr/bin/time", "-l", "-o", timing, *cmd]
    return subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, timeout=90, check=True)


def correctness(source):
    for check, count in [("CHECK_ONLY", 1), ("CHECK_QUANTUM", 2)]:
        result = run(source, True, check=check)
        oracle = run(source, True, check=check, hard=True)
        assert result.stdout == oracle.stdout, (result, oracle)
        assert result.stdout.split() == [ANSWER] * count, result.stdout
        report = re.search(r"^direct-counted: entries=(\d+) iterations=(\d+)$", result.stderr, re.M)
        assert report and int(report[1]) and int(report[2]), result.stderr
        assert "direct-counted:" not in oracle.stderr, oracle.stderr
        assert "direct-counted:" not in run(source, False, check=check).stderr
        if count == 1:
            assert int(report[2]) == 4_999_245, result.stderr
        print(check, result.stdout.strip(), report[0])
    pgo = run(source, True, check="CHECK_PROFILE")
    assert pgo.stdout == run(source, True, hard=True, check="CHECK_PROFILE").stdout
    assert "direct-counted: entries=0 iterations=0" in pgo.stderr, pgo.stderr
    print("CHECK_PROFILE", pgo.stdout.strip())


def measure(source, out, pairs):
    out.mkdir(parents=True, exist_ok=False)
    samples = []
    for i in range(pairs):
        block = {}
        for enabled in (i % 2, 1 - i % 2):
            timing = out / f"pair-{i}-{enabled}.time"
            p = run(source, enabled, timing=timing)
            assert "direct-counted:" not in p.stderr, p.stderr
            rows = [line.split() for line in p.stdout.splitlines()]
            assert len(rows) == 5 and all(row[0] == ANSWER for row in rows), p.stdout
            receipt = {"warm_ms": [float(row[1]) for row in rows]}
            for name in ("instructions retired", "maximum resident set size"):
                receipt[name] = int(re.search(r"^\s*(\d+)\s+" + name + "$", timing.read_text(), re.M)[1])
            block["on" if enabled else "off"] = receipt
        samples.append(block)
    summary = {}
    for arm in ("off", "on"):
        summary[arm] = {name: median(median(b[arm][name]) if name == "warm_ms" else b[arm][name]
                                     for b in samples) for name in samples[0][arm]}
    (out / "results.json").write_text(json.dumps({"blocks": samples, "medians": summary}, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pairs", type=int, default=0)
    parser.add_argument("--out", type=Path)
    opts = parser.parse_args()
    if opts.pairs and (opts.pairs < 2 or opts.out is None):
        parser.error("supply --out and at least two pairs")
    with tempfile.TemporaryDirectory(prefix="bender-counted-pi-") as temp:
        source = Path(temp) / "pi.ben"
        source.write_text(extract("bender/perf.ben", "(def pisum-vol", "# -----") + DRIVER)
        correctness(source)
        if opts.pairs:
            measure(source, opts.out, opts.pairs)
