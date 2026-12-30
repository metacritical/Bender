"""AI-authored, checksummed Bender/SBCL application panel."""
import argparse
from functools import lru_cache
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BENDER = ROOT / "build/bender"
SBCL = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit"]
# (size, calls) in driver order. Each call's seed is its zero-based index.
CASES = {
    "fib": (26, 8),
    "tak": (18, 32),
    "binary-trees": (12, 128),
    "hash-lookup": (4096, 8),
    "closures": (2048, 8),
    "symbols": (8192, 16),
    "sorting": (8192, 6),
    "matrix": (64, 8),
}


@lru_cache(None)
def tak(x, y, z):
    if y >= x:
        return z
    return tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))


def reference(name, n, seed):
    if name == "fib":
        a, b = 0, 1
        for _ in range(n - seed % 2):
            a, b = b, a + b
        return a
    if name == "tak":
        return tak(n, 12, 6) + seed  # shifting all inputs shifts the answer
    if name == "binary-trees":
        return 2 ** (n - seed % 2 + 1) - 1
    if name == "hash-lookup":
        # 73 is coprime to 2*n: eight visits per key, half misses.
        assert math.gcd(73, 2 * n) == 1
        return 8 * (n * (seed - 1) + 3 * sum(range(n)))
    if name == "closures":
        return sum(range(32 * n)) + 32 * (sum(range(n)) + seed * n)
    if name == "symbols":
        acc = seed
        for _ in range(8):
            for i in reversed(range(n)):
                acc = (acc + 7, acc - 3, 2 * acc)[(i + seed) % 3] % 65537
        return acc
    if name == "sorting":
        x = seed + 1
        data = []
        for _ in range(n):
            x = x * 48271 % 2147483647
            data.append(x % 65536)
        return sum(i * x for i, x in enumerate(sorted(data), 1))
    if name == "matrix":
        # Integer numerators, computing each output dot product independently.
        a = [(i + seed) % 17 - 8 for i in range(n * n)]
        b = [(7 * i + seed) % 19 - 9 for i in range(n * n)]
        return sum((i * n + j + 1) * sum(a[i * n + k] * b[k * n + j] for k in range(n))
                   for i in range(n) for j in range(n))
    raise ValueError(name)


def run(*args):
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"))
    result = subprocess.run(args, cwd=ROOT, env=env, capture_output=True,
                            text=True, timeout=300)
    if result.returncode or "registration refused" in result.stderr:
        raise RuntimeError((args, result.returncode, result.stdout[-1000:], result.stderr[-2000:]))
    return result.stdout.strip()


def parse(output, checksums):
    times = {}
    for line in output.splitlines():
        name, warm, total, elapsed = line.split(",")
        if name in times or name not in checksums:
            raise ValueError(f"Unexpected or repeated row: {line}")
        if (int(warm), int(total)) != checksums[name]:
            raise ValueError(f"Expected {checksums[name]}, got {line}")
        times[name] = float(elapsed)
        if not (math.isfinite(times[name]) and times[name] > 0):
            raise ValueError(f"Invalid time: {line}")
    if times.keys() != checksums.keys():
        raise ValueError(f"Missing rows: {checksums.keys() - times.keys()}")
    return times


def commands(out):
    source = HERE / "panel.ben"
    peers = {"source": [BENDER, source]}
    for name, flag in (("aot", "--no-wpo"), ("wpo", "--wpo")):
        exe = out / name
        run(BENDER, "build", source, "--release", flag, "--no-pgo",
            "--no-incremental", "-o", exe)
        peers[name] = [exe]
    for name in ("default", "declared"):
        fasl = out / (name + ".fasl")
        policy = ["--eval", "(push :panel-declared *features*)"] if name == "declared" else []
        run(*SBCL, "--non-interactive", *policy, "--eval",
            f'(compile-file "bench/spec-lisp-panel/panel.lisp" :output-file {json.dumps(str(fasl))})')
        peers[name] = [*SBCL, "--script", fasl]
    return peers


def orders(names):
    # Five-arm Williams design as in bench/wpo_aot_loops.py.
    for row in ((0, 1, 4, 2, 3), (3, 2, 4, 1, 0)):
        for shift in range(5):
            yield [names[(i + shift) % 5] for i in row]


def panel(out, smoke):
    report = {
        "bender": run(BENDER, "-v"),
        "sbcl": run("sbcl", "--version"),
        "platform": platform.platform(),
        "smoke": smoke,
        "cases": CASES,
        "sha256": {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                   for p in (HERE / "panel.ben", HERE / "panel.lisp", HERE / "run.py", BENDER)},
        "checksums": {},
        "blocks": [],
    }
    for name, (size, calls) in CASES.items():
        values = [reference(name, size, seed) for seed in range(calls)]
        report["checksums"][name] = (values[0], sum(values))
    peers = commands(out)
    args = [str(x) for pair in CASES.values() for x in pair]
    for order in orders(list(peers)):
        times = {}
        for name in order:
            try:
                times[name] = parse(run(*peers[name], *args), report["checksums"])
            except ValueError as exc:
                raise ValueError(f"{name}: {exc}") from exc
        report["blocks"].append({"order": order, "ms": times})
        if smoke:
            break
    if not smoke:
        report["median_ms"] = {
            k: {name: statistics.median(b["ms"][name][k] for b in report["blocks"])
                for name in peers} for k in CASES}
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="one block, no timing summary")
    with TemporaryDirectory(prefix="spec-lisp-panel-") as directory:
        print(json.dumps(panel(Path(directory), parser.parse_args().smoke), indent=2))
