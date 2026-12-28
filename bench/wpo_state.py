"""AI-authored FASTA comparison of two built Stage 1 checkouts."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import time

from bench_all import ROOT, PASSES
from benchmarksgame.game_fasta_reference import checked_digest, render


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--compare-codegen", action="store_true",
                        help="compare different emitters as well as runtimes")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_LANES="0")
    source = ROOT / "bench/benchmarksgame/fasta.ben"
    size = 700000
    expected = checked_digest(size, render(size))
    report = dict(platform=platform.platform(), source=sha(source), size=size,
                  stdout_sha256=expected, builds={}, blocks_ms=[])
    for name, root in [("off", ROOT), ("previous", args.reference.resolve()), ("current", ROOT)]:
        flags = {f"BENDER_WPO_{p}": "1" for p in PASSES} if name != "off" else {}
        compiler = root / "build/bender"
        info = dict(revision=subprocess.check_output(["git", "rev-parse", "HEAD"],
                                                     cwd=root, text=True).strip(),
                    compiler=sha(compiler), runtime=sha(root / "build/libbender.a"))
        report["builds"][name] = info
        for probe in (False, True):
            exe = out / (name + ("-profile" if probe else ""))
            with exe.with_suffix(".log").open("wb") as log:
                subprocess.run([compiler, "--aot", source, "--native", "--no-auto-pgo",
                                "--no-jit", *(["--native-telemetry"] if probe else []), "-o", exe],
                               cwd=root, env=dict(env, BENDER_TOOLS=str(root / "tools"), **flags),
                               check=True, stdout=log, stderr=subprocess.STDOUT, timeout=240)
            if probe:
                work = out / f"{name}.json"
                result = subprocess.run([exe, "--work-profile", work, "1000"], env=env,
                                        check=True, capture_output=True, timeout=60)
                if result.stdout != render(1000) or b"registration refused" in result.stderr:
                    raise RuntimeError(f"{name}: failed profile")
                info["work"] = json.loads(work.read_text())["deterministic"]
            else:
                info["executor"] = sha(out / f"{name}-native/native.c")
    builds = report["builds"]
    report["same_executor_c"] = builds["previous"]["executor"] == builds["current"]["executor"]
    if not args.compare_codegen and not report["same_executor_c"]:
        raise RuntimeError("generated C changed across runtimes")
    if builds["current"]["work"]["chained_calls"] != 16000:
        raise RuntimeError("captured calls did not execute")
    arms = list(builds)
    for block in range(-1, 12):
        order = arms[block % 3:] + arms[:block % 3]
        if block % 2:
            order.reverse()
        row = {}
        for name in order:
            with (out / "stdout").open("wb") as stream:
                start = time.perf_counter_ns()
                p = subprocess.run([out / name, str(size)], env=env, stdout=stream,
                                   stderr=subprocess.PIPE, check=True, timeout=90)
                row[name] = (time.perf_counter_ns() - start) / 1e6
            if p.stderr or sha(out / "stdout") != expected:
                raise RuntimeError(f"{name}: invalid timed run")
        if block >= 0:
            report["blocks_ms"].append(row)
    report["median_ms"] = {a: statistics.median(r[a] for r in report["blocks_ms"]) for a in arms}
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["median_ms"])


if __name__ == "__main__":
    main()
