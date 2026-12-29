"""AI-authored balanced comparison of three local pair uses on macOS arm64."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shlex
import statistics
import subprocess

from micro.panel.chez import executable as chez


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "bench/pair-count"
BUILD = ROOT / "build"
CLI = BUILD / "bender"
ARMS = ("native", "wpo", "count", "c", "sbcl", "chez")
RET = {"pair-count": (3, 2), "pair-observe": (5, 2), "pair-sum": (6, 4)}
N = 100_000
CHECKSUM = 3 * N * (N - 1) // 2 - 993 * N


def orders():
    # Balance both launch position and adjacent competitors.
    for start in range(6):
        row = tuple(ARMS[(start + step) % 6] for step in (0, 1, -1, 2, -2, 3))
        yield row
        yield row[::-1]


def parse(output):
    fields = output.decode("ascii").strip().split(",")
    if len(fields) != 2 or int(fields[0]) != CHECKSUM:
        raise ValueError(output)
    ms = float(fields[1])
    if not math.isfinite(ms) or ms <= 0:
        raise ValueError(output)
    return ms


def check_counts(log):
    counts = {}
    for line in log.decode().splitlines():
        if not line.startswith("pair-count-census "):
            continue
        _, name, *fields = line.split()
        hits, misses, ops, *pcs = map(int, fields)
        end = RET[name][0]
        # Each function runs once in each iteration, in both batches.
        if (name in counts or hits != 2 * N or misses or ops != hits * end
                or pcs != [hits] * end + [0]):
            raise ValueError(line)
        counts[name] = dict(hits=hits, misses=misses, ops=ops, retired=pcs)
    if counts.keys() != RET.keys():
        raise ValueError(counts)
    return counts


def compare_bodies(timed, probe):
    """Only the probe's work-event calls may vary inside the machine entry path."""
    if "bender_native_work_event(" in timed:
        raise ValueError("work-event calls in timed code")
    plain = re.sub(r"bender_native_work_event\(d,\w+,BENDER_WORK_\w+\); ", "", probe)
    if plain != timed or plain == probe:
        raise ValueError("instrumented and timed bodies differ outside the work events")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def run_comparison(out, revision, version):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TIMESLICE="0",
               BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_SHARED_STACKS="0", LC_ALL="C")
    commands = []

    def run(args, **settings):
        commands.append(dict(argv=list(map(str, args)), settings=settings))
        p = subprocess.run(args, cwd=out, env={**env, **settings}, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=180)
        if p.returncode:
            raise RuntimeError((args, p.stdout[-1000:], p.stderr[-2000:]))
        return p

    runtime = {f: digest(BUILD / f) for f in ("bender", "libbender.a", "bender.h")}
    sources = {f.name: digest(f) for f in SOURCE.glob("control.*")}
    report = dict(revision=revision, version=version, runtime=runtime, sources=sources,
                  calls_per_function=N, checksum=CHECKSUM, settings={k: v for k, v in env.items()
                                                                   if k.startswith("BENDER_")},
                  commands=commands, builds={}, platform=platform.platform())
    source = SOURCE / "control.ben"
    parse(run([CLI, "--no-jit", source, str(N)]).stdout)
    cc = shlex.split(os.environ.get("CC", "clang"))
    for arm in (*ARMS[:3], "probe"):
        active = arm in ("count", "probe")
        exe = out / arm
        opts = dict(BENDER_WPO_PAIR_COUNT=str(int(active)), BENDER_WPO_AOT_MACHINE="1",
                    BENDER_WPO_SITES=str(int(arm == "probe")), XDG_CACHE_HOME=str(out / (arm + "-cache")))
        built = run([CLI, "build", source, "--no-jit", "--no-pgo", "--no-incremental",
                     "--no-wpo" if arm == "native" else "--wpo", "-o", exe], **opts)
        log = built.stdout + built.stderr
        (out / f"{arm}.log").write_bytes(log)
        plans = re.findall(r"^wpo-machine-pair-count (\d+) (\S+) return=(\d+) length=(\d+)$",
                           log.decode(), re.M)
        ids = {name: ident for ident, name, _, _ in plans}
        generated = out / f"{arm}-native"
        code = generated / "native.c"
        bodies = re.findall(r"^#define NX_PAIR_COUNT_FRAME_(\d+) 1$", code.read_text(), re.M)
        if ({name: (int(pc), int(length)) for _, name, pc, length in plans} != (RET if active else {})
                or len(plans) != len(set(ids.values())) or sorted(bodies) != sorted(ids.values())):
            raise ValueError((arm, plans, bodies))
        report["builds"][arm] = dict(binary=digest(exe), native=digest(code), sites=ids)
        if arm != "probe":
            continue
        if ids != report["builds"]["count"]["sites"]:
            raise ValueError("probe and timed sites differ")
        compare_bodies((out / "count-native/native.c").read_text(), code.read_text())
        tags = [f"-D{prefix}_TAG=nx_{ids[name]}" for name, prefix in
                zip(RET, ("COUNT", "OBSERVE", "SUM"))]
        census = out / "census"
        run([*cc, "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off", "-UNDEBUG",
             "-DBENDER_AOT_NATIVE_INIT", "-I", BUILD, "-I", ROOT / "src/include",
             "-I", ROOT / "src/conf", "-I", generated, *tags, exe.with_suffix(".c"),
             ROOT / "test/c/wpo-pair-count-census.c", BUILD / "libbender.a",
             *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl")), "-o", census])
        witness = run([census, str(N)])
        (out / "census.log").write_bytes(witness.stderr)
        parse(witness.stdout)
        report["probe"] = dict(binary=digest(census), counts=check_counts(witness.stderr))
    run([*cc, "-std=c11", "-O3", "-ffp-contract=off", "-fno-fast-math",
         SOURCE / "control.c", "-o", out / "c"])
    report["builds"]["c"] = dict(binary=digest(out / "c"))
    launch = {arm: [out / arm, str(N)] for arm in ARMS[:4]}
    launch.update(sbcl=["sbcl", "--noinform", "--no-userinit", "--no-sysinit",
                        "--script", SOURCE / "control.lisp", str(N)],
                  chez=[chez(), "--script", SOURCE / "control.ss", str(N)])
    for args in launch.values():
        parse(run(args).stdout)
    samples = []
    for block, order in enumerate(orders(), 1):
        times = {arm: parse(run(launch[arm]).stdout) for arm in order}
        samples.append(dict(revision=revision, block=block, iterations=N, checksum=CHECKSUM,
                            order=" ".join(order), **{arm + "_ms": times[arm] for arm in ARMS}))
    if (any(digest(BUILD / f) != h for f, h in runtime.items())
            or any(digest(SOURCE / f) != h for f, h in sources.items())
            or git("status", "--porcelain") or git("rev-parse", "HEAD") != revision):
        raise ValueError("checkout, source or runtime changed during measurement")
    report["median_ms"] = {arm: statistics.median(r[arm + "_ms"] for r in samples) for arm in ARMS}
    report["wins"] = {arm: sum(r["count_ms"] < r[arm + "_ms"] for r in samples)
                      for arm in ARMS if arm != "count"}
    report["samples"] = samples
    with (out / "timings.csv").open("x", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(samples[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(samples)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["probe"]["counts"], report["median_ms"], report["wins"], sep="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    target = parser.parse_args().out.resolve()
    sha = git("rev-parse", "HEAD")
    compiler = subprocess.check_output([CLI, "-v"], text=True).strip()
    if (platform.system() != "Darwin" or platform.machine() != "arm64" or git("status", "--porcelain")
            or not compiler.endswith("-" + git("log", "-1", "--format=%h"))
            or ROOT in target.parents or target.exists()):
        parser.error("use a matching clean macOS arm64 build and a fresh external directory")
    target.mkdir(parents=True)
    run_comparison(target, sha, compiler)
