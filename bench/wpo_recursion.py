"""AI-authored Stage 1 recursive selection check, timed separately from telemetry."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time

from bench_all import ROOT, PASSES
from micro.panel import chez
from stalin import suite
import ruby_native


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build(out, source, old_tools, env):
    out.mkdir()
    images = {}
    hashes = {}
    for label, tools in (("off", ROOT / "tools"), ("before", old_tools), ("after", ROOT / "tools")):
        flags = {f"BENDER_WPO_{name}": "1" for name in PASSES} if label != "off" else {}
        image = out / label
        with (out / f"{label}.log").open("wb") as stream:
            subprocess.run([ROOT / "build/bender", "--aot", source, "--native", "--no-jit",
                            "--no-auto-pgo", "-o", image], check=True, cwd=ROOT,
                           stdout=stream, stderr=subprocess.STDOUT, timeout=300,
                           env=dict(env, BENDER_TOOLS=str(tools), **flags))
        images[label] = [image]
        hashes[label] = digest(out / f"{label}-native/native.c")
    if hashes["before"] == hashes["after"] or hashes["off"] != hashes["after"]:
        raise RuntimeError(f"unexpected executor selection for {source}: {hashes}")
    return images, hashes


def measure(commands, expected, env):
    rows = []
    order = list(commands)
    # One warm-up, then a complete rotation. Each mode runs in each
    # position equally often; no concurrent jobs, retries or dropped samples.
    blocks = len(order) if len(order) >= 5 else 2 * len(order)
    for block in range(-1, blocks):
        position = block % len(order)
        for label in order[position:] + order[:position]:
            load = os.getloadavg()[0]
            start = time.perf_counter_ns()
            proc = subprocess.run(commands[label], env=env, stdin=subprocess.DEVNULL,
                                  capture_output=True, check=True, timeout=150)
            elapsed = (time.perf_counter_ns() - start) / 1e6
            if proc.stdout != expected or b"registration refused" in proc.stderr:
                raise RuntimeError(f"{label}: invalid execution in block {block}")
            if block >= 0:
                rows.append(dict(block=block, arm=label, ms=elapsed, load1=load))
    return {"samples": rows, "median_ms": {
        arm: statistics.median(row["ms"] for row in rows if row["arm"] == arm)
        for arm in commands}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference-tools", required=True, type=Path)
    parser.add_argument("--tak-source", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    old = args.reference_tools.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_LANES="0")
    ports = ROOT / "bench/stalin/ports"
    work = ROOT / "bench/micro/ruby-native"
    tak, tak_hashes = build(out / "tak", ports / "tak-family.ben", old, env)
    fib, fib_hashes = build(out / "fib", work / "work.ben", old, env)
    tak = {name: [*cmd, "tak"] for name, cmd in tak.items()}
    for commands, path, source in [(tak, out / "tak/c", ports / "tak.c"),
                                   (fib, out / "fib/c", work / "work.c")]:
        subprocess.run(["cc", "-O2", "-pthread", source, "-o", path], check=True)
        commands["c"] = [path]
    tak["sbcl"] = [shutil.which("sbcl") or "sbcl", "--noinform", "--no-sysinit", "--no-userinit",
                   "--script", ports / "tak.lisp"]
    scheme = out / "tak/app.ss"
    scheme.write_text(suite.select_dialect(args.tak_source.read_text(), "Chez"))
    tak["chez"] = [chez.executable(), "--script", scheme]
    report = {"arch": platform.machine(), "stage1": digest(ROOT / "build/bender"),
              "compiler_version": subprocess.check_output([ROOT / "build/bender", "--version"],
                                                         text=True).strip(),
              "planner_sha256": [digest(d / "callgraph-native-lib.ben") for d in (old, ROOT / "tools")],
              "executor_sha256": {"tak": tak_hashes, "fib": fib_hashes},
              "tak_source_sha256": digest(args.tak_source), "results": {}}
    report["results"]["tak"] = measure(tak, suite.KNOWN_STDOUT["tak"], env)
    for name in ("fib-1", "fib-12"):
        argv, oracle = ruby_native.CASES[name]
        commands = {mode: [*cmd, *argv] for mode, cmd in fib.items()}
        report["results"][name] = measure(commands, oracle.encode(), env)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    for name, result in report["results"].items():
        print(name, result["median_ms"])


if __name__ == "__main__":
    main()
