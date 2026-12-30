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
import sys
import time

from benchmarksgame.game_fasta_reference import render, write_verified_stdin
from wpo_jit_report import copy_counts, linked_copy_counts
from wpo_linked_copy_pairs import (ARMS, PROFILE, SWITCH, TIMER, pair_order, pair_reason,
                                   pair_summary)

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
GAME = ROOT / "bench/benchmarksgame"
CASES = {
    "mandelbrot": ("200", "1000"),
    "spectralnorm": ("100", "800"),
    "nbody": ("1000", "300000"),
    "fannkuch": ("7", "9"),
    "update": ("20000", "2000000"),
    "fasta": ("1000", "100000"),
    "binary-trees": ("10", "13"),
    "k-nucleotide": ("1000", "400000"),
}
CONTROLS = {"mixed": ("20000", "2000000")}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def instrument(text):
    # NX_TICK precedes some guards. Count the subset with explicit retirement
    # points, in the normal (no retirement tracing) branch of the macro.
    instrumented = re.sub(rb"(?m)^#define NX_RETIRE\(K\) \(\(void\)0\)$",
                          b"#define NX_RETIRE(K) wpo_measure_retire()", text)
    return re.subn(rb"(?m)^([ \t]*if \([^\n]+ \{ /\* WPO branch \*/)$",
                   rb"wpo_measure_branch();\n\1", instrumented)


def telemetry_command(exe, record):
    # A new --production build with telemetry changes the PGO key.
    source = exe.parent / (exe.name + "-native/native.c")
    text = source.read_bytes()
    if digest(text) != record["native"] or digest(exe.with_suffix(".c").read_bytes()) != record["image"]:
        raise RuntimeError("saved translation units changed")
    instrumented, sites = instrument(text)
    if sites != text.count(b"/* WPO branch */") or (sites and not record["accepted"]):
        raise RuntimeError("unexpected profile-guided branch emission")
    record["branch_sites"] = sites
    probe = source.with_name("measure.c")
    probe.write_bytes(b"void wpo_measure_branch(void);\nvoid wpo_measure_retire(void);\n" + instrumented)
    record["instrumented"] = digest(probe.read_bytes())
    frameworks = ("Metal", "Foundation", "MetalPerformanceShaders",
                  "MetalPerformanceShadersGraph", "IOSurface")
    return [os.environ.get("CC", "cc"), "-O3", "-fwrapv", "-fno-math-errno",
            "-fno-trapping-math", "-ffp-contract=off", "-w", "-DBENDER_AOT_NATIVE_INIT",
            "-DBENDER_AOT_TRAINED=1", "-DBENDER_NATIVE_TELEMETRY=1", "-I", ROOT / "build",
            "-I", ROOT / "src/include", exe.with_suffix(".c"), probe, ROOT / "bench/wpo_jit_probe.c",
            ROOT / "build/libbender.a", *(x for f in frameworks for x in ("-framework", f)),
            "-lm", "-lpthread", "-o", exe.with_suffix(".probe")]


def jit_counts(log, records=None):
    values, = re.findall(r"^auto-jit: (.+)$", log, re.M)
    counts = {k: int(v) for k, v in re.findall(r"([\w-]+)=(\d+)", values)}
    counts["regions"] = re.findall(r"^direct-.+$", log, re.M)
    if counts["entries"] and not counts["compiled"]:
        raise RuntimeError("JIT entries without published plans")
    if records is not None:
        feedback, = re.findall(r"^jit-feedback: records=(\d+) matches=(\d+) rejected=0$", log, re.M)
        counts["records"], counts["matches"] = map(int, feedback)
        entries, = re.findall(r"^jit-seeded: entries=(\d+)$", log, re.M)
        counts["seeded"] = int(entries)
        if (counts["records"] != records or counts["seeded"] > counts["entries"]
                or (counts["seeded"] and not counts["matches"]) or (counts["matches"] and not records)):
            raise RuntimeError("inconsistent JIT feedback")
    return counts


def linked_copy_site_count(log):
    return len(re.findall(rb"^wpo-jit-copy (\d+) (\d+)$", log, re.M))


def native_work(path, stderr):
    stats = json.loads(path.read_text())["deterministic"]
    hits, = re.findall(rb"^wpo-branch-hits: (\d+)$", stderr, re.M)
    retired, = re.findall(rb"^wpo-retired: (\d+)$", stderr, re.M)
    return dict(native_entries=stats["native_entries"], native_ops=stats["native_ops"],
                branch_hits=int(hits), retired=int(retired))


def check_timed_stderr(label, stderr, native):
    if stderr and (not native or not re.fullmatch(
            rb"native_init: registered [1-9][0-9]* wrappers\n", stderr)):
        raise RuntimeError(f"{label}: unexpected timed diagnostics: {stderr[:500]}")


def measure(name, base, rounds, array_copy=False, linked_copy=False, linked_pair_jobs=None):
    base.mkdir()
    layout = name == "update"
    mixed = name == "mixed"
    source = GAME / (name + ".ben")
    if layout:
        source = ROOT / "test/fixtures/wpo-spec-result.ben"
    if mixed:
        source = ROOT / "test/fixtures/direct-jit-feedback.ben"
    train, size = (CONTROLS if mixed else CASES)[name]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(XDG_CACHE_HOME=str(base / "cache"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_NUM_THREADS="1", BENDER_LANES="0",
               BENDER_AUTO_PGO_MIN_CALLS="1", LC_ALL="C")
    native_env = dict(env, BENDER_WPO_JIT_COPY="1") if linked_copy else env
    quiet = dict(env, BENDER_NO_PROFILE="1")
    jit = dict(quiet, BENDER_JIT_LOOPS="1", BENDER_JIT_INDEXED="1",
               BENDER_JIT_VECTOR_UPDATE="1", BENDER_JIT_CAPTURE_BOUND="1",
               BENDER_JIT_ARRAY_COPY=str(int(array_copy)))
    off = dict(quiet, BENDER_JIT="off")
    stdin_case = name == "k-nucleotide"
    train_args = ["f64", train] if layout else [] if stdin_case else [train]
    if mixed:
        train_args.extend(["2", "f64", "1"])
    info = dict(source=digest(source.read_bytes()), training=train_args, builds={}, panels={},
                array_copy=array_copy, linked_copy=linked_copy)
    input_path = Path(os.devnull)
    if stdin_case:
        input_path = GAME / "expected/input.1000.fa"
        info["stdin"] = {train: digest(input_path.read_bytes()),
                         size: write_verified_stdin(base / "input.fa")}

    def run(argv, settings, expected=None):
        with input_path.open("rb") as stream:
            start = time.perf_counter_ns()
            r = subprocess.run(argv, cwd=base, env=settings, stdin=stream,
                               capture_output=True, timeout=240)
            ms = (time.perf_counter_ns() - start) / 1e6
        if r.returncode or (expected is not None and r.stdout != expected):
            raise RuntimeError(f"{argv}: exit {r.returncode} or output mismatch: {r.stderr[-1400:]}")
        return r, ms

    def build(target, label, *args):
        result, ms = run([CLI, "build", source, "--no-incremental", *args, "-o", target],
                         env if target == vm else native_env)
        log = result.stdout + result.stderr
        (base / (label + ".log")).write_bytes(log)
        accepted = sum(map(int, re.findall(rb"wpo-profile .*?accepted=(\d+)", log)))
        sites = linked_copy_site_count(log)
        if sites and (not linked_copy or target == vm):
            raise RuntimeError(f"{label}: unexpected linked array copy emission")
        record = dict(ms=ms, flags=args, binary=digest(target.read_bytes()), accepted=accepted,
                      image=digest(target.with_suffix(".c").read_bytes()), linked_copy_sites=sites)
        info["builds"][label] = record
        if target != vm:
            record["native"] = digest((base / (target.name + "-native/native.c")).read_bytes())
        return accepted

    def train_jit(exe, record):
        result, ms = run([exe, *train_args], dict(jit, BENDER_JIT_TRAIN="1",
                                                  BENDER_JIT_REPORT="1"), oracle)
        (base / (exe.name + ".training.log")).write_bytes(result.stderr)
        profile, = re.findall(rf"^jit-profile: ({PROFILE})$".encode(), result.stderr, re.M)
        record.update(jit_train_ms=ms, records=profile.count(b":") - 1)
        if linked_pair_jobs is not None:
            record["profile_sha256"] = digest(profile)
        return profile.decode()

    vm, static, trained = (base / arm for arm in ("vm", "static", "trained"))
    oracle = run([CLI, "--no-jit", source, *train_args], off)[0].stdout
    check = "knucleotide" if stdin_case else name
    if mixed and oracle != mixed_output(train):
        raise RuntimeError("mixed training output mismatch")
    if not layout and not mixed and oracle != (GAME / f"expected/{check}.{train}.out").read_bytes():
        raise RuntimeError(f"{name} failed canonical check")
    build(vm, "vm", "--dev")
    profile = train_jit(vm, info["builds"]["vm"])
    if build(static, "static", "--production", "--no-pgo"):
        raise RuntimeError("unexpected static feedback")
    if build(trained, "cold", "--production"):
        raise RuntimeError("unexpected cached feedback")
    _, info["native_train_ms"] = run([trained, *train_args], dict(env, BENDER_JIT="off",
                                                                 BENDER_WPO_TRAIN_VM="1"), oracle)
    accepted = build(trained, "trained", "--production")
    residual = train_jit(trained, info["builds"]["trained"])
    for exe in (static, trained):
        record = info["builds"][exe.name]
        run(telemetry_command(exe, record), quiet)
        record["telemetry"] = digest(exe.with_suffix(".probe").read_bytes())
    # The diagnostic executable has its own UUID. Train it independently,
    # then require the exact same residual shapes as the timed launcher.
    info["joint_training"] = {}
    joint = train_jit(trained.with_suffix(".probe"), info["joint_training"])
    if sorted(joint[:-1].split(":")[2:]) != sorted(residual[:-1].split(":")[2:]):
        raise RuntimeError("residual JIT training differs between probe and timed build")
    if stdin_case:
        input_path = base / "input.fa"
    modes = {
        "vm": (vm, off),
        "vm+jit": (vm, jit),
        "vm+jit+pgo": (vm, dict(jit, BENDER_JIT_PROFILE=profile)),
        "native+wpo": (static, off),
        "native+wpo+pgo": (trained, off),
        "native+wpo+pgo+jit": (trained, dict(jit, BENDER_JIT_PROFILE=residual)),
    }
    held_out = []
    for kind in (("f64", "f32", "array") if layout else ("",)):
        args = [kind, size] if layout else [] if stdin_case else [size]
        if mixed:
            args.extend(["2", "f64", "1"])
        wanted = run([CLI, "--no-jit", source, *args], off)[0].stdout
        if mixed and wanted != mixed_output(size):
            raise RuntimeError("mixed held-out output mismatch")
        if stdin_case and wanted != (GAME / f"expected/perf/{name}.{size}.out").read_bytes():
            raise RuntimeError("held-out K-nucleotide output differs from the pinned result")
        if name == "fasta" and wanted != render(int(size)):
            raise RuntimeError("held-out FASTA output differs from the independent oracle")
        probes, disabled, work = {}, {}, {}
        trained_sites = info["builds"]["trained"]["linked_copy_sites"]
        joint_linked_entries = 0
        for label, exe in (("static", static), ("trained", trained), ("joint", trained)):
            path = base / f"{label}.{kind or name}.work.json"
            probe = exe.with_suffix(".probe")
            if label == "joint":
                # Only generated native counters run. The --work-profile
                # switch would suppress JIT and change VM dispatch policy.
                settings = dict(jit, BENDER_JIT_REPORT="1", BENDER_JIT_PROFILE=joint,
                                WPO_JOINT_REPORT=str(path))
                result, _ = run([probe, *args], settings, wanted)
                probes["joint"] = jit_counts(result.stderr.decode(), info["joint_training"]["records"])
                if linked_copy:
                    joint_linked_entries, _ = linked_copy_counts(
                        probes["joint"], copy_counts(probes["joint"], array_copy), trained_sites)
            else:
                result, _ = run([probe, "--work-profile", path, *args], off, wanted)
                # Output parity under deopt controls. Some executors may
                # still run; the no-JIT VM above supplies the actual oracle.
                run([exe, *args], dict(off, BENDER_NATIVE_FORCE_DEOPT="1",
                                       BENDER_NATIVE_NO_CONTINUATION="1"), wanted)
            (base / f"{label}.{kind or name}.work.log").write_bytes(result.stderr)
            work[label] = native_work(path, result.stderr)
            if work[label]["branch_hits"] and not info["builds"][exe.name]["branch_sites"]:
                raise RuntimeError("branch hits without emitted sites")
        for arm, (exe, settings) in modes.items():
            result, _ = run([exe, *args], dict(settings, BENDER_JIT_REPORT="1"), wanted)
            (base / f"{arm}.{kind or name}.log").write_bytes(result.stderr)
            text = result.stderr.decode()
            if "+jit" in arm:
                records = info["builds"][exe.name]["records"] if "BENDER_JIT_PROFILE" in settings else None
                counts = jit_counts(text, records)
                linked_entries = 0
                if linked_copy:
                    linked_entries, _ = linked_copy_counts(
                        counts, copy_counts(counts, array_copy), info["builds"][exe.name]["linked_copy_sites"])
                if not counts["entries"] or not counts["compiled"]:
                    disabled[arm] = "JIT enabled, zero machine-code entries"
                elif exe == vm and records is not None and not counts["seeded"]:
                    disabled[arm] = "no execution of a feedback-seeded JIT plan"
                elif exe == trained and not probes["joint"]["entries"]:
                    disabled[arm] = "no JIT entry alongside native work"
                elif exe == trained and trained_sites and not joint_linked_entries:
                    disabled[arm] = "no completed linked copy alongside native work"
                elif exe == trained and trained_sites and not linked_entries:
                    disabled[arm] = "no completed linked copy in the uninstrumented probe"
                probes[arm] = counts
            elif "auto-jit:" in text:
                raise RuntimeError(f"{arm}: unexpected JIT")
            if exe != vm:
                evidence = work["joint" if "+jit" in arm else exe.name]
                if not all(evidence[k] for k in ("native_entries", "native_ops", "retired")):
                    disabled[arm] = "no confirmed native instruction retirement"
                elif exe == trained and (not accepted or not evidence["branch_hits"]):
                    disabled[arm] = "no executed profile-guided branch observed"
            # Warm the filesystem separately from diagnostic runs.
            run([exe, *args], settings, wanted)
        # Keep diagnostic overhead samples even for unconsumed configurations.
        # They are excluded from scored medians and paired wins.
        blocks = []
        for i in range(rounds):
            # Balance launch position and first-order carryover over six blocks.
            order = [list(modes)[(i + j) % 6] for j in (0, 1, 5, 2, 4, 3)]
            row = {}
            for arm in order:
                exe, settings = modes[arm]
                r, row[arm] = run([exe, *args], settings, wanted)
                check_timed_stderr(arm, r.stderr, native=exe != vm)
            blocks.append(row)
        raw = {arm: statistics.median(b[arm] for b in blocks) for arm in modes} if rounds else {}
        medians = {arm: ms for arm, ms in raw.items() if arm not in disabled}
        pairs = (("vm+jit", "vm"), ("vm+jit+pgo", "vm+jit"), ("native+wpo", "vm+jit"),
                 ("native+wpo+pgo", "native+wpo"), ("native+wpo+pgo+jit", "native+wpo+pgo"))
        wins = {f"{a} vs {b}": sum(row[a] < row[b] for row in blocks)
                for a, b in pairs if a in medians and b in medians}
        info["panels"][kind or name] = dict(args=args, expected=digest(wanted), probes=probes,
                                           work=work, diagnostic_ms=raw, wins=wins,
                                           unscored=disabled, blocks_ms=blocks, median_ms=medians)
        print(kind or name, "ms", {k: round(v, 3) for k, v in medians.items()},
              "entries", {k: v["entries"] for k, v in probes.items()}, "unscored", disabled, flush=True)
        if linked_pair_jobs is not None:
            held_out.append((kind or name, args, wanted))

    def measure_linked_pairs():
        build = info["builds"]["trained"]
        probe = trained.with_suffix(".probe")
        settings = dict(jit, BENDER_JIT="on")
        runtime_env = {key: value for key, value in settings.items()
                       if key.startswith("BENDER_") or key in ("LC_ALL", "XDG_CACHE_HOME")}
        arm_settings = {arm: dict(settings, BENDER_JIT_PROFILE=residual, **{SWITCH: value})
                        for arm, value in ARMS.items()}
        info["linked_pair_execution"] = dict(
            cwd=str(base), env=runtime_env, profiles=dict(launcher=residual, joint=joint),
            binaries=dict(launcher=build["binary"], joint=build["telemetry"]),
            stdin=dict(path=str(input_path), sha256=info["stdin"][size] if stdin_case else None))

        def verify_inputs():
            if (digest(trained.read_bytes()) != build["binary"]
                    or digest(probe.read_bytes()) != build["telemetry"]
                    or digest(source.read_bytes()) != info["source"]
                    or (stdin_case and digest(input_path.read_bytes()) != info["stdin"][size])):
                raise RuntimeError("linked-pair inputs changed")

        verify_inputs()
        for label, args, wanted in held_out:
            path = base / f"linked-pairs.{label}.work.json"
            commands = {key: [str(exe), *args] for key, exe in (("launcher", trained), ("joint", probe))}
            probe_env = {"launcher": {"BENDER_JIT_REPORT": "1"},
                         "joint": {"BENDER_JIT_REPORT": "1", "WPO_JOINT_REPORT": str(path)}}
            evidence = {}
            for arm, timed_env in arm_settings.items():
                result, _ = run(commands["launcher"], dict(timed_env, **probe_env["launcher"]), wanted)
                (base / f"linked-pairs.{label}.{arm}.log").write_bytes(result.stderr)
                launcher = jit_counts(result.stderr.decode(), build["records"])
                joint_settings = dict(timed_env, **probe_env["joint"])
                joint_settings["BENDER_JIT_PROFILE"] = joint
                result, _ = run(commands["joint"], joint_settings, wanted)
                (base / f"linked-pairs.{label}.{arm}.work.log").write_bytes(result.stderr)
                work = native_work(path, result.stderr)
                # Both arms run with the same environment apart from the gate.
                # Save this arm's fresh report before the other arm can write it.
                path.rename(base / f"linked-pairs.{label}.{arm}.work.json")
                evidence[arm] = dict(launcher=launcher, joint=jit_counts(
                    result.stderr.decode(), info["joint_training"]["records"]), work=work)
                result, _ = run(commands["launcher"], timed_env, wanted)
                check_timed_stderr(arm, result.stderr, native=True)
            reason = pair_reason(evidence, build, info["joint_training"]["records"], label)
            blocks = []
            for i in range(rounds):
                block = {}
                for arm in pair_order(i):
                    result, block[arm] = run(commands["launcher"], arm_settings[arm], wanted)
                    check_timed_stderr(arm, result.stderr, native=True)
                blocks.append(block)
            medians, wins = pair_summary(blocks, reason)
            info["panels"][label]["linked_pairs"] = dict(
                args=list(args), expected=digest(wanted), commands=commands, probe_env=probe_env,
                probes=evidence, blocks_ms=blocks, unscored=reason, median_ms=medians, wins=wins)
            print(label, "linked pairs", medians or reason, "wins", wins, flush=True)
        verify_inputs()

    if linked_pair_jobs is not None:
        linked_pair_jobs.append((name, measure_linked_pairs))
    return info


def mixed_output(size):
    n = int(size)
    return f"{10*n} {n} {n+1} {n+2} {n+2}\n".encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--only", choices=(*CASES, *CONTROLS), action="append")
    parser.add_argument("--blocks", type=int, default=6, help="multiple of six; 0 for verification only")
    parser.add_argument("--array-copy", action="store_true", help="enable counted array copies in all JIT arms")
    parser.add_argument("--linked-copy", action="store_true",
                        help="emit native WPO calls to JIT array copies (requires --array-copy)")
    parser.add_argument("--linked-pairs", action="store_true",
                        help="run separate linked-copy on/off pairs (requires both copy switches and 6+ blocks)")
    args = parser.parse_args()
    if args.linked_pairs and (not args.array_copy or not args.linked_copy or args.blocks < 6):
        parser.error("--linked-pairs requires --array-copy, --linked-copy and at least six blocks")
    if args.linked_copy and not args.array_copy:
        parser.error("--linked-copy requires --array-copy")
    if args.blocks < 0 or args.blocks % 6:
        parser.error("use zero or a positive multiple of six")
    names = args.only or list(CASES)
    if args.linked_pairs and len(set(names)) != len(names):
        parser.error("--linked-pairs requires distinct workloads")
    out = args.out.resolve()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = subprocess.check_output([CLI, "-v"], text=True).strip()
    if not rev.startswith(version.rsplit("-", 1)[-1]) or subprocess.check_output(
            ["git", "status", "--porcelain"], cwd=ROOT):
        parser.error("requires clean checkout and matching DIRECT_JIT_LOOPS=1 build")
    out.mkdir(parents=True)
    def hashes():
        return {f: digest((ROOT / "build" / f).read_bytes())
                for f in ("bender", "libbender.a", "libbender-vm.a", "bender.h")}
    result = dict(revision=rev, compiler=version, platform=platform.platform(),
                  sha256=hashes(), cases={})
    linked_pair_jobs = [] if args.linked_pairs else None
    if args.linked_pairs:
        result["linked_pairs"] = dict(
            authorship="AI-authored diagnostic", command=[sys.executable, *sys.argv],
            options=dict(array_copy=args.array_copy, linked_copy=args.linked_copy,
                         linked_pairs=args.linked_pairs, blocks=args.blocks, workloads=names),
            timer=TIMER, switch=SWITCH, values=ARMS)
    failures = []
    for name in names:
        try:
            result["cases"][name] = measure(name, out / name, args.blocks, args.array_copy,
                                            args.linked_copy, linked_pair_jobs)
        except Exception as exc:
            failures.append(name)
            result["cases"][name] = {"error": str(exc)}
            print(name, exc, flush=True)
        (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    pair_failures = []
    # Keep all paired launches out of the six-mode experiment's schedule.
    if not failures and linked_pair_jobs is not None:
        for name, job in linked_pair_jobs:
            try:
                job()
            except Exception as exc:
                pair_failures.append(name)
                result["cases"][name]["linked_pair_error"] = str(exc)
                print(name, exc, flush=True)
            (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    if (result["sha256"] != hashes() or subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip() != rev
            or subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT)):
        raise RuntimeError("build inputs changed during measurement")
    if failures:
        raise SystemExit(f"failed: {failures}")
    result["verified"] = True
    if linked_pair_jobs is not None:
        result["linked_pairs"]["verified"] = not pair_failures
    (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    if pair_failures:
        raise SystemExit(f"linked pairs failed: {pair_failures}")


if __name__ == "__main__":
    main()
