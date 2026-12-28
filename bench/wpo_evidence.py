"""AI-authored opt-in WPO executor and runtime evidence. No timing claims."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile

from bench_all import PASSES, ROOT
from stalin import suite, takr


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixtures(directory, scheme):
    game = ROOT / "bench/benchmarksgame"
    for name in ("nbody", "fasta"):
        yield name, game / (name + ".ben"), "1000", (game / "expected" / (name + ".1000.out")).read_bytes()
    yield "tak", ROOT / "bench/stalin/ports/tak-family.ben", "tak", suite.KNOWN_STDOUT["tak"]
    if scheme:
        yield "takr", takr.stage(scheme, directory, "bender-aot-native"), None, suite.KNOWN_STDOUT["takr"]


def collect(directory, source, argument, oracle, enabled, mutual=False, raw=False):
    directory.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NATIVE_EXPLAIN_RECURSION="1")
    if enabled:
        env.update({"BENDER_WPO_" + key: "1" for key in PASSES})
    if mutual:
        env["BENDER_WPO_MUTUAL"] = "1"
    if raw:
        env["BENDER_WPO_RAW_MUTUAL"] = "1"
    exe = directory / "app"
    log = directory / "build.log"
    with log.open("wb") as stream:
        subprocess.run([ROOT / "build/bender", "--aot", source, "--native", "--no-jit",
                        "--native-telemetry", "--no-auto-pgo", "-o", exe],
                       cwd=ROOT, env=env, stdout=stream, stderr=subprocess.STDOUT,
                       timeout=300, check=True)
    profile = directory / "work.json"
    args = [exe, "--work-profile", profile]
    if argument is not None:
        args.append(argument)
    result = subprocess.run(args, cwd=directory, env=env, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, check=True, timeout=150)
    if result.stdout != oracle:
        raise RuntimeError(f"output mismatch: {directory}")
    native = directory / "app-native"
    data = json.loads(profile.read_text())
    if data.get("schema") != 1:
        raise ValueError(f"unknown work profile: {profile}")
    return {
        "executor_sha256": digest(native / "native.c"),
        "image_sha256": digest(exe),
        "executor_list": (native / "native-executors.txt").read_text().splitlines(),
        "recursive_analysis": [line for line in log.read_text(errors="replace").splitlines()
                               if line.startswith("wpo-recursion ")],
        "work": data,
    }


def run(directory, scheme):
    compiler = ROOT / "build/bender"
    report = {"revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                                  text=True).strip(),
              "compiler_sha256": digest(compiler), "arch": platform.machine(),
              "requested_on": list(PASSES), "cases": {}}
    for case, source, argument, oracle in fixtures(directory, scheme):
        path = directory / case
        path.mkdir()
        row = {"source_sha256": digest(source), "argument": argument,
               "stdout_sha256": hashlib.sha256(oracle).hexdigest()}
        for mode in ("off", "on"):
            row[mode] = collect(path / mode, source, argument, oracle, mode == "on")
            if digest(compiler) != report["compiler_sha256"] or digest(source) != row["source_sha256"]:
                raise RuntimeError("compiler or workload changed")
        if row["off"]["recursive_analysis"]:
            raise RuntimeError("unexpected off-arm recursive WPO diagnostics")
        if case == "tak" and platform.machine().lower() in ("arm64", "aarch64"):
            if not any(" prefer-resumable " in line and "tak" in line for line in row["on"]["recursive_analysis"]):
                raise RuntimeError("missing Tak native chain decision; inspect tak/on/build.log")
            for mode in ("off", "on"):
                if not any(line.startswith("recursive-native ") and line.endswith(" tak")
                           for line in (path / mode / "build.log").read_text().splitlines()):
                    raise RuntimeError(f"missing Tak resumable executor: {mode}")
                # Both arms could lose attachment together. This fixed input
                # normally dispatches 11,033 instructions outside the chain.
                count = row[mode]["work"]["deterministic"]["interpreted_dispatches"]
                if type(count) is not int or not 0 < count < 100_000:
                    raise RuntimeError(f"unexpected Tak dispatch count: {mode} {count}")
            # Resumable recursion is outside the frame executor counters.
            if row["on"]["work"]["deterministic"]["interpreted_dispatches"] > \
                    row["off"]["work"]["deterministic"]["interpreted_dispatches"] * 2:
                raise RuntimeError("Tak VM dispatch regression")
        if case == "takr" and platform.machine().lower() in ("arm64", "aarch64"):
            row["mutual"] = collect(path / "mutual", source, argument, oracle, True, True)
            work = row["mutual"]["work"]["deterministic"]
            if not (work["native_entries"] > 0 and 0 < work["interpreted_dispatches"] < 100_000):
                raise RuntimeError(f"missing guarded recursive execution: {work}")
            row["raw"] = collect(path / "raw", source, argument, oracle, True, raw=True)
            raw = row["raw"]["work"]["deterministic"]
            if not (raw["native_entries"] > 0 and
                    raw["interpreted_dispatches"] < row["off"]["work"]["deterministic"]["interpreted_dispatches"]):
                raise RuntimeError(f"missing raw recursive execution: {raw}")
        row["same_executor_c"] = row["off"]["executor_sha256"] == row["on"]["executor_sha256"]
        report["cases"][case] = row
        print(case, "same executor C:", row["same_executor_c"], flush=True)
    (directory / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--takr", type=Path, help="optional original public-domain takr.sc")
    options = parser.parse_args()
    if options.out:
        target = options.out.resolve()
        target.mkdir(parents=True)
    else:
        target = Path(tempfile.mkdtemp(prefix="wpo-evidence-", dir=ROOT / "build"))
    print("Evidence:", target, flush=True)
    run(target, options.takr)
