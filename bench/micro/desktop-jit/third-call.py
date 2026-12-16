"""AI-authored paired admission screen for the direct ARM64 leaf JIT."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import time

ROOT = Path(__file__).resolve().parents[3]
SOURCE = """(defn main [&]
  (def f (eval-string "(fn [x y] FORM)"))
  (def calls (scan-number (os/getenv "CALLS")))
  (var total 0)
  (def start (os/clock :monotonic))
  (repeat calls (+= total (f 0.5 2)))
  (printf "%.9f,%.17g" (- (os/clock :monotonic) start) total))
"""


def compare(out, scratch):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
               XDG_CACHE_HOME=str(scratch / "cache"))
    form = "y"
    for _ in range(12):
        form = f"(+ (* {form} x) y)"
    src, image = scratch / "leaf.ben", scratch / "leaf"
    src.write_text(SOURCE.replace("FORM", form))

    def invoke(argv, **extra):
        start = time.perf_counter_ns()
        result = subprocess.run(argv, cwd=ROOT, env={**env, **extra},
                                stdin=subprocess.DEVNULL, capture_output=True,
                                text=True, check=True, timeout=120)
        return result, (time.perf_counter_ns() - start) / 1e6

    _, build_ms = invoke([ROOT / "build/bender", "--aot", src, "--native",
                          "--no-auto-pgo", "--jit=arm64", "-o", image])
    cases = {}
    for count in (2, 3, 64, 256, 2048, 200000):
        blocks = []
        for block in range(-1, 15):
            arms = ["off", "control", "third"]
            offset = block % len(arms)
            order = arms[offset:] + arms[:offset]
            if block % 2:
                order.reverse()
            rows = {}
            for arm in order:
                p, wall_ms = invoke([image], CALLS=str(count), BENDER_JIT_REPORT="1",
                                    BENDER_JIT="off" if arm == "off" else "arm64",
                                    BENDER_JIT_EARLY="1" if arm == "third" else "0")
                elapsed, answer = map(float, p.stdout.split(","))
                assert answer == count * 2 * (2 - 2**-12), p.stdout
                compile_ms = 0
                if arm == "off":
                    assert "auto-jit:" not in p.stderr, p.stderr
                else:
                    threshold = 3 if arm == "third" else 256
                    match = re.search(r"compiled=(\d+) entries=(\d+) .* compile-ns=(\d+)", p.stderr)
                    assert match and int(match[1]) == int(count >= threshold), p.stderr
                    assert int(match[2]) == max(0, count + 1 - threshold), p.stderr
                    compile_ms = int(match[3]) / 1e6
                rows[arm] = dict(wall_ms=wall_ms, batch_ms=elapsed * 1000, compile_ms=compile_ms)
            if block >= 0:
                blocks.append(rows)
        summary = {a: {key: median(b[a][key] for b in blocks) for key in blocks[0][a]}
                   for a in blocks[0]}
        cases[count] = dict(blocks=blocks, medians=summary)
        print(count, json.dumps(summary), flush=True)
    receipt = dict(offline_build_ms=build_ms,
                   image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(), cases=cases)
    with out.open("x") as handle:
        json.dump(receipt, handle, indent=2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory(prefix="jit-third-call-") as scratch:
        compare(args.receipt.resolve(), Path(scratch))
