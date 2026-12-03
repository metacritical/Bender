"""AI-authored same-source AOT backend screen; not a Julia suite score."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import time

ROOT = Path(__file__).resolve().parents[3]


def run(out, tcc):
    out.mkdir(parents=True, exist_ok=False)
    env = {"PATH": "/usr/bin:/bin", "HOME": str(out), "LC_ALL": "C",
           "BENDER_TOOLS": str(ROOT / "tools"), "BENDER_NO_PROFILE": "1"}
    form = "y"
    for _ in range(12):
        form = f"(+ (* {form} x) y)"
    src = out / "numeric.ben"
    src.write_text('''(defn main [&]
  (def f (eval-string "(fn [x y] FORM)"))
  (def calls (scan-number (os/getenv "CALLS" "2048")))
  (def rounds (scan-number (os/getenv "ROUNDS" "1")))
  (for trial 0 rounds
    (var total 0)
    (def start (os/clock :monotonic))
    (for i 0 calls (+= total (f 0.5 (band i 15))))
    (printf "%.9f,%.17g" (- (os/clock :monotonic) start) total)))
'''.replace("FORM", form))
    arms = ("off", "arm64", "tinycc", "clang")
    offline = {}

    def invoke(cmd, **more):
        start = time.monotonic()
        v = subprocess.run(cmd, cwd=ROOT, env={**env, **more}, capture_output=True, text=True, timeout=120)
        if v.returncode:
            raise RuntimeError(v.stderr)
        return v, (time.monotonic() - start) * 1000

    for a in arms:
        select = ["--no-jit"] if a == "off" else [f"--jit={a}"]
        if a == "tinycc":
            select += ["--jit-tcc-lib", tcc]
        _, offline[a] = invoke([ROOT / "build/bender", "--aot", src, "--native", "--no-auto-pgo", *select, "-o", out / a])
    result = {"authorship": "AI-authored AOT residual numeric leaf backend screen",
              "binary_sha256": {a: hashlib.sha256((out / a).read_bytes()).hexdigest() for a in arms},
              "source_sha256": hashlib.sha256(src.read_bytes()).hexdigest(), "offline_build_ms": offline}
    for case, calls, rounds in (("short", 2048, 1), ("warm", 200000, 7)):
        blocks = []
        # Two position-balanced passes in reverse order.
        for i in range(8):
            order = [arms[(i + j) % 4] for j in (0, 1, 3, 2)]
            if i >= 4:
                order.reverse()
            block = {}
            for a in order:
                p, ms = invoke([out / a], CALLS=str(calls), ROUNDS=str(rounds), BENDER_JIT_REPORT="1")
                samples = [row.split(",") for row in p.stdout.splitlines()]
                assert len(samples) == rounds
                assert all(float(v) == (calls // 16) * 120 * (2 - 2**-12) for _, v in samples)
                compile_ms = 0
                if a != "off":
                    m = re.search(r"compiled=1 entries=(\d+) .* backend=" + a + r" compile-ns=(\d+)", p.stderr)
                    assert m and int(m[1]) == calls * rounds - 255, p.stderr
                    compile_ms = int(m[2]) / 1e6
                else:
                    assert "auto-jit:" not in p.stderr
                times = [float(t) * 1000 for t, _ in samples]
                block[a] = dict(process_ms=ms, compile_ms=compile_ms, first_batch_ms=times[0],
                                steady_batch_ms=median(times[1:]) if rounds > 1 else None)
            blocks.append(block)
        summary = {a: {k: median(b[a][k] for b in blocks) if blocks[0][a][k] is not None else None
                       for k in blocks[0][a]} for a in arms}
        result[case] = dict(calls_per_batch=calls, batches=rounds, blocks=blocks, summary=summary)
        print(case, json.dumps(summary), flush=True)
    (out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--tinycc", required=True, type=Path)
    a = p.parse_args()
    run(a.out.resolve(), a.tinycc.resolve(strict=True))
