"""AI-authored held-out VM/JIT and native WPO comparisons, macOS ARM64."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
GAME = ROOT / "bench/benchmarksgame"
CASES = {
    "mandelbrot": ("200", "1000"),
    "spectralnorm": ("100", "800"),
    "nbody": ("1000", "300000"),
    "fannkuch": ("7", "9"),
    "update": ("20000", "2000000"),
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def measure(name, base, rounds):
    base.mkdir()
    layout = name == "update"
    source = ROOT / "test/fixtures/wpo-spec-result.ben" if layout else GAME / (name + ".ben")
    train, size = CASES[name]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(XDG_CACHE_HOME=str(base / "cache"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_NUM_THREADS="1", BENDER_LANES="0",
               BENDER_AUTO_PGO_MIN_CALLS="1", LC_ALL="C")
    quiet = dict(env, BENDER_NO_PROFILE="1")
    jit = dict(quiet, BENDER_JIT_LOOPS="1", BENDER_JIT_INDEXED="1", BENDER_JIT_VECTOR_UPDATE="1")
    off = dict(quiet, BENDER_JIT="off")
    train_args = ["f64", train] if layout else [train]
    info = dict(source=digest(source.read_bytes()), training=train_args, builds={}, panels={})

    def run(argv, settings, expected=None):
        start = time.perf_counter_ns()
        r = subprocess.run(argv, cwd=base, env=settings, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=240)
        ms = (time.perf_counter_ns() - start) / 1e6
        if r.returncode or (expected is not None and r.stdout != expected):
            raise RuntimeError(f"{argv}: exit {r.returncode} or output mismatch: {r.stderr[-1400:]}")
        return r, ms

    def build(target, label, *args):
        result, ms = run([CLI, "build", source, "--no-incremental", *args, "-o", target], env)
        log = result.stdout + result.stderr
        (base / (label + ".log")).write_bytes(log)
        accepted = sum(map(int, re.findall(rb"wpo-profile .*?accepted=(\d+)", log)))
        record = dict(ms=ms, flags=args, binary=digest(target.read_bytes()), accepted=accepted)
        info["builds"][label] = record
        if target != vm:
            record["native"] = digest((base / (target.name + "-native/native.c")).read_bytes())
        return accepted

    def train_jit(exe):
        result, ms = run([exe, *train_args], dict(jit, BENDER_JIT_TRAIN="1",
                                                  BENDER_JIT_REPORT="1"), oracle)
        profile, = re.findall(rb"^jit-profile: (J1:[0-9a-f]{32}(?::[0-9a-f]+)*\.)$", result.stderr, re.M)
        (base / (exe.name + ".training.log")).write_bytes(result.stderr)
        info["builds"][exe.name].update(jit_train_ms=ms, records=profile.count(b":") - 1)
        return profile.decode()

    vm, static, trained = (base / arm for arm in ("vm", "static", "trained"))
    oracle = run([CLI, "--no-jit", source, *train_args], off)[0].stdout
    if not layout and oracle != (GAME / f"expected/{name}.{train}.out").read_bytes():
        raise RuntimeError(f"{name} failed canonical check")
    build(vm, "vm", "--dev")
    profile = train_jit(vm)
    if build(static, "static", "--production", "--no-pgo", "--no-jit"):
        raise RuntimeError("unexpected static feedback")
    if build(trained, "cold", "--production"):
        raise RuntimeError("unexpected cached feedback")
    _, info["native_train_ms"] = run([trained, *train_args], dict(env, BENDER_JIT="off",
                                                                 BENDER_WPO_TRAIN_VM="1"), oracle)
    accepted = build(trained, "trained", "--production")
    residual = train_jit(trained)
    modes = {
        "vm": (vm, off),
        "vm+jit": (vm, jit),
        "vm+jit+pgo": (vm, dict(jit, BENDER_JIT_PROFILE=profile)),
        "native+wpo": (static, off),
        "native+wpo+pgo": (trained, off),
        "native+wpo+pgo+jit": (trained, dict(jit, BENDER_JIT_PROFILE=residual)),
    }
    for kind in (("f64", "f32", "array") if layout else ("",)):
        args = [kind, size] if layout else [size]
        wanted = run([CLI, "--no-jit", source, *args], off)[0].stdout
        probes, disabled = {}, {}
        for arm, (exe, settings) in modes.items():
            result, _ = run([exe, *args], dict(settings, BENDER_JIT_REPORT="1"), wanted)
            text = result.stderr.decode()
            if "+jit" in arm:
                values, = re.findall(r"^auto-jit: (.+)$", text, re.M)
                counts = {k: int(v) for k, v in re.findall(r"([\w-]+)=(\d+)", values)}
                counts["regions"] = re.findall(r"^direct-.+$", text, re.M)
                if "BENDER_JIT_PROFILE" in settings:
                    feedback, = re.findall(r"^jit-feedback: records=(\d+) matches=(\d+) rejected=0$", text, re.M)
                    counts["records"], counts["matches"] = map(int, feedback)
                    if exe == vm and not counts["matches"]:
                        disabled[arm] = "no matching JIT warmup observation"
                probes[arm] = counts
            elif "auto-jit:" in text:
                raise RuntimeError(f"{arm}: unexpected JIT")
            if exe == trained and not accepted:
                disabled[arm] = "no accepted native training evidence"
            # Warm the filesystem separately from diagnostic runs.
            run([exe, *args], settings, wanted)
        active = [arm for arm in modes if arm not in disabled]
        blocks = []
        for i in range(rounds):
            # Balance launch position and first-order carryover over six blocks.
            order = [list(modes)[(i + j) % 6] for j in (0, 1, 5, 2, 4, 3)]
            row = {}
            for arm in order:
                if arm in disabled:
                    continue
                exe, settings = modes[arm]
                r, row[arm] = run([exe, *args], settings, wanted)
                if r.stderr:
                    raise RuntimeError(f"{arm}: unexpected timed diagnostics: {r.stderr[:500]}")
            blocks.append(row)
        medians = {arm: statistics.median(b[arm] for b in blocks) for arm in active} if rounds else {}
        info["panels"][kind or name] = dict(args=args, expected=digest(wanted), probes=probes,
                                           unscored=disabled, blocks_ms=blocks, median_ms=medians)
        print(kind or name, "ms", {k: round(v, 3) for k, v in medians.items()},
              "entries", {k: v["entries"] for k, v in probes.items()}, "unscored", disabled, flush=True)
    return info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--only", choices=CASES, action="append")
    parser.add_argument("--blocks", type=int, default=6, help="multiple of six; 0 for verification only")
    args = parser.parse_args()
    if args.blocks < 0 or args.blocks % 6:
        parser.error("use zero or a positive multiple of six")
    out = args.out.resolve()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = subprocess.check_output([CLI, "-v"], text=True).strip()
    if not rev.startswith(version.rsplit("-", 1)[-1]) or subprocess.check_output(
            ["git", "status", "--porcelain"], cwd=ROOT):
        parser.error("requires clean checkout and matching DIRECT_JIT_LOOPS=1 build")
    out.mkdir(parents=True)
    result = dict(revision=rev, compiler=version, platform=platform.platform(),
                  sha256=digest(CLI.read_bytes()), cases={})
    failures = []
    for name in args.only or CASES:
        try:
            result["cases"][name] = measure(name, out / name, args.blocks)
        except Exception as exc:
            failures.append(name)
            result["cases"][name] = {"error": str(exc)}
            print(name, exc, flush=True)
        (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    if failures:
        raise SystemExit(f"failed: {failures}")


if __name__ == "__main__":
    main()
