"""AI-authored benchmark of the public Spec tester API in three Bender modes."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BENDER = ROOT / "build/bender"
SOURCE = HERE / "workloads.ben"
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "bench"))
from micro.panel.measure import run_once


FLAGS = {
    "vm": ["--no-jit", "-w", "0"],
    "aot": ["--release", "--no-wpo", "--no-pgo", "--no-jit", "--no-incremental"],
    "wpo": ["--production", "--no-pgo", "--no-jit", "--no-incremental"],
}
WORK = {
    "fixtures": (4096, "rows"),
    "validation": (8192, "rows"),
    "permutations": (720, "rows"),
    "property": (4096, "rows"),
    "detect_failure": (3072, "rows"),
    "shrinking": (64, "failures"),
    "serialize": (73758, "bytes"),
    "deserialize": (73758, "bytes"),
    "replay": (4096, "rows"),
    "reference": (4096, "rows"),
}


def parse(output):
    lines = output.splitlines()
    if len(lines) != len(WORK) + 1 or lines[-1] != "verified 2048130207":
        raise ValueError(f"missing verified fixture checksum or unexpected output: {output!r}")
    times = {}
    for expected, line in zip(WORK, lines):
        name, value = line.split()
        seconds = float(value)
        if name != expected or not math.isfinite(seconds) or seconds <= 0:
            raise ValueError(f"invalid timing for {expected}: {line!r}")
        times[name] = seconds
    return times


def summarize(samples):
    metrics = {}
    for name, (count, unit) in WORK.items():
        values = [sample["seconds"][name] for sample in samples]
        median = statistics.median(values)
        metrics[name] = {"median_seconds": median, unit: count, f"{unit}_per_second": count / median}
    return {"metrics": metrics, "peak_rss_bytes": max(s["peak_rss_bytes"] for s in samples),
            "samples": samples}


def fingerprints():
    lib = ROOT / "lib/bender"
    files = [SOURCE, HERE / "run.py", lib / "clj/spec.ben", *sorted((lib / "clj/spec").glob("*.ben")),
             *sorted((lib / "spec").glob("*.ben"))]
    return {str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest() for path in files}


def benchmark(out, count):
    # run_once overlays the current environment; explicitly remove inherited flags.
    env = {key: None for key in os.environ if key.startswith("BENDER_")}
    env.update(BENDER_PATH=str(ROOT / "lib"), BENDER_TOOLS=str(ROOT / "tools"),
               BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_LANES="0",
               BENDER_JIT="off", XDG_CACHE_HOME=str(out / "cache"), LC_ALL="C")
    build_env = {k: v for k, v in {**os.environ, **env}.items() if v is not None}

    def checked(cmd):
        p = subprocess.run(cmd, cwd=out, env=build_env, capture_output=True, text=True, timeout=240)
        if p.returncode:
            raise RuntimeError(f"{cmd}: exit {p.returncode}\n{p.stdout}\n{p.stderr}")
        return p.stdout.strip()

    version = checked([BENDER, "-v"])
    sources = fingerprints()
    commands = {"vm": [BENDER, *FLAGS["vm"], SOURCE]}
    for mode in ("aot", "wpo"):
        exe = out / mode
        checked([BENDER, "build", SOURCE, *FLAGS[mode], "-o", exe])
        commands[mode] = [exe]

    samples = {mode: [] for mode in commands}
    modes = list(commands)
    for _ in range(count):
        for mode in modes:
            result = run_once(commands[mode], env, spin_bin=None, cwd=out, timeout=120)
            if result["rc"] or result["rss_bytes"] <= 0:
                raise RuntimeError(f"{mode}: {result}")
            samples[mode].append({"seconds": parse(result["stdout"]),
                                  "peak_rss_bytes": result["rss_bytes"]})
        modes = modes[1:] + modes[:1]
    if sources != fingerprints():
        raise RuntimeError("Spec or benchmark sources changed during the run; retry on a stable checkout")
    return {
        "schema": 1, "benchmark": "spec-tester", "authorship": "AI-authored",
        "bender": version, "platform": platform.platform(), "flags": FLAGS,
        "source_sha256": sources,
        "seed": 12345, "fixture_checksum": 2048130207,
        "modes": {mode: summarize(runs) for mode, runs in samples.items()},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--samples", type=int, default=3, help="fresh processes per mode (default 3)")
    args = parser.parse_args()
    if args.samples < 1:
        parser.error("--samples must be positive")
    with tempfile.TemporaryDirectory(prefix="spec-tester-") as tmp:
        report = benchmark(Path(tmp), args.samples)
    print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
