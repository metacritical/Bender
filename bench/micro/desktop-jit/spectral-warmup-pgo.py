"""AI-authored two-observation PGO pilot with unhinted spectral norm."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
import time
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
GAME = ROOT / "bench/benchmarksgame"
sys.path.insert(0, str(HERE.parent / "panel"))
from measure import SINGLE_THREAD_ENV
from pgo import train


def run(cmd, log, env, *, expected=None, usage=None):
    argv = cmd if usage is None else ["/usr/bin/time", "-l", "-o", usage, *cmd]
    start = time.perf_counter_ns()
    proc = subprocess.run(argv, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                          capture_output=True, timeout=180)
    ms = (time.perf_counter_ns() - start) / 1e6
    log.with_suffix(".out").write_bytes(proc.stdout)
    log.with_suffix(".err").write_bytes(proc.stderr)
    if proc.returncode or (expected is not None and expected != proc.stdout):
        raise ValueError(f"{cmd}: exit or output check failed; see {log}.err")
    receipt = {"process_ms": ms}
    if usage is not None:
        match = re.search(r"^\s*(\d+)\s+instructions retired$", usage.read_text(), re.M)
        if not match:
            raise ValueError(f"missing instruction counter: {usage}")
        receipt["instructions"] = int(match[1])
    return proc.stdout, receipt


def preserve(exe, out, label):
    native = exe.with_name(exe.name + "-native")
    c = (native / "native.c").read_text()
    (out / f"{label}-native.c.txt").write_text(c)
    manifest = (native / "native-executors.txt").read_text()
    (out / f"{label}-executors.txt").write_text(manifest)
    return c, manifest


def audit(bender, out, n):
    out.mkdir(parents=True, exist_ok=False)
    stock = GAME / "spectralnorm.ben"
    text, count = re.subn(r" \{:hint \{:params \[[^\n\]]+\] :returns :\w+\}\}", "",
                          stock.read_text())
    if count != 4 or ":hint" in text:
        raise ValueError("expected just the four known hints in the stock program")
    source = out / "unhinted.ben"
    source.write_text(text)
    digest = sha256(source.read_bytes()).hexdigest()
    ignored = {key: None for key in os.environ if key.startswith(("BENDER_", "JANET_"))}
    overrides = {**ignored, **SINGLE_THREAD_ENV, "BENDER_LANES": "0",
                 "BENDER_TOOLS": str(ROOT / "tools"), "BENDER_NO_PROFILE": "1"}
    env = {k: v for k, v in {**os.environ, **overrides}.items() if v is not None}
    flags = ["--native", "--no-jit", "--native-telemetry"]
    run(["uname", "-smr"], out / "host", env)
    run(["clang", "--version"], out / "clang-version", env)
    run([bender, "--version"], out / "bender-version", env)
    profiles, samples = {}, {label: [] for label in ("vm", "cold", "trained")}
    profile_args = [str(n)]
    with TemporaryDirectory(dir=out) as tmp:
        work = Path(tmp)
        cc = work / "reference"
        run(["clang", "-O3", "-ffp-contract=off", "-fno-fast-math",
             GAME / "ports/c/spectralnorm.c", "-o", cc], out / "clang", env)
        oracle, _ = run([cc, *profile_args], out / "reference", env)
        if not re.fullmatch(rb"\d\.\d{9}\n", oracle):
            raise ValueError("unexpected C reference output")
        vm = [bender, "--no-jit", source]
        cold = work / "cold"
        _, build = run([bender, "--aot", source, *flags, "--no-auto-pgo", "-o", cold],
                       out / "cold-build", env)
        cold_c, cold_manifest = preserve(cold, out, "cold")
        # Normal warm-ups for the controls, two recorded warm-ups for PGO.
        for i in range(1, 3):
            for label, cmd in (("vm", vm), ("cold", [cold])):
                _, receipt = run([*cmd, *profile_args], out / f"{label}-{i}", env, expected=oracle)
                samples[label].append({"launch": i, "phase": "warmup", **receipt})
        executable, workflow = train(SimpleNamespace(log=print), bender=str(bender),
                                     source=source, out=out, executable="trained",
                                     args=profile_args, cwd=str(ROOT), env=overrides,
                                     flags=flags, verify=lambda stdout: stdout == oracle)
        trained = Path(executable)
        try:
            trained_c, trained_manifest = preserve(trained, out, "trained")
            build_log = Path(workflow[-1]["log"]).read_text()
            gate = ("profile-seed Au 1 array", "profile-seed Atu 1 array")
            if not all(token in build_log for token in gate):
                raise ValueError("PGO did not seed both unhinted receiver parameters")
            for label, code in (("cold", cold_c), ("trained", trained_c)):
                if ("/* inlined A */" not in code
                        or "bender_native_helper_nested_ok(" not in code):
                    raise ValueError(f"{label} did not emit the guarded inline helper")
            words = r"^static const uint32_t nx_\d+_words\[\] = .+$"
            cold_words = re.findall(words, cold_c, re.M)
            if not cold_words or cold_words != re.findall(words, trained_c, re.M):
                raise ValueError("original executor bytecode missing or differed across builds")
            for i, step in enumerate(s for s in workflow if s["phase"].startswith("observe-")):
                samples["trained"].append({"launch": i + 1, "phase": "profile",
                                           "process_ms": step["process_ms"]})
            commands = {"vm": vm, "cold": [cold], "trained": [trained]}
            # Rotate measured launches so no arm always runs first.
            orders = (("vm", "cold", "trained"), ("cold", "trained", "vm"), ("trained", "vm", "cold"))
            for i, order in enumerate(orders, 3):
                for label in order:
                    stem = out / f"{label}-{i}"
                    _, receipt = run([*commands[label], *profile_args], stem, env,
                                     expected=oracle, usage=stem.with_suffix(".time"))
                    samples[label].append({"launch": i, "phase": "measured", **receipt})
            for label, exe in (("cold", cold), ("trained", trained)):
                telemetry = out / f"{label}-work.json"
                run([exe, "--work-profile", telemetry, *profile_args],
                    out / f"{label}-work", env, expected=oracle)
                profiles[label] = json.loads(telemetry.read_text())
                loop_counts = {r["name"]: r["ops"] for r in profiles[label]["top_native_ops"]}
                if not all(loop_counts.get(name, 0) for name in ("Au", "Atu")):
                    raise ValueError(f"{label} did not execute both native loops")
            run([bender, source, *profile_args], out / "source-jit",
                dict(env, BENDER_JIT_LOOPS="1", BENDER_JIT_REPORT="1"), expected=oracle)
            if sha256(source.read_bytes()).hexdigest() != digest:
                raise ValueError("input changed during pilot")
            for suffix in (".c", "-native/native.c"):
                path = Path(str(trained) + suffix)
                path.rename(path.with_name(path.name + ".txt"))
        finally:
            trained.unlink(missing_ok=True)
    summary = {"n": n, "revision": subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT,
               stdin=subprocess.DEVNULL, capture_output=True, text=True, check=True,
               timeout=10).stdout.strip(), "source_sha256": digest,
               "bender_sha256": sha256(bender.read_bytes()).hexdigest(),
               "oracle": oracle.decode().strip(), "offline_cold_build_ms": build["process_ms"],
               "pgo_steps": workflow, "samples": samples, "work_profiles": profiles,
               "emitted_c_equal": cold_c == trained_c,
               "cold_executors": cold_manifest.splitlines(), "trained_executors": trained_manifest.splitlines()}
    for label, rows in samples.items():
        timed = [row for row in rows if row["phase"] == "measured"]
        print(label, median(r["process_ms"] for r in timed), "ms;",
              median(r["instructions"] for r in timed), "instructions")
    (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--n", type=int, default=600)
    args = parser.parse_args()
    if not 1 <= args.n <= 2000:
        parser.error("use a workload size in [1, 2000]")
    audit(args.bender.resolve(), args.out.resolve(), args.n)
