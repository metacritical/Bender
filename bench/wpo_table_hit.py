"""Measure process wall time for linked table-hit regions on canonical K-nucleotide.

AI-authored by OpenAI GPT-6.2 Sol Fast.

Requires Python 3 and a host C compiler. Run `make clean` first; the target
builds Bender with native executors enabled before starting the panel:
    make bench-wpo-table-hit NATIVE_EXECUTORS=1 ARGS='--out NEW_DIRECTORY'
Add --verify-only to omit timings, or run just the linked fixture with:
    make test-wpo-table-hit NATIVE_EXECUTORS=1
"""

import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import tempfile
import time

from benchmarksgame.game_fasta_reference import write_verified_stdin
from benchmarksgame.game_knucleotide_reference import WIDTHS
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, GAME, REGISTRATION, ROOT, WPO, fingerprint, sha256
from wpo_table_report import TRACE_ENV, compiler_invocations, compiler_recorder, timed_compile


CLI = ROOT / "build/bender"
SOURCE = GAME / "k-nucleotide.ben"
C_SOURCE = GAME / "ports/c/k-nucleotide.c"
FIXTURE = ROOT / "test/suite-wpo-table-hit.ben"
SIZES = (1000, 400000)
EXPECTED = {
    1000: GAME / "expected/knucleotide.1000.out",
    400000: GAME / "expected/perf/k-nucleotide.400000.out",
}
ARMS = ("ordinary", "reuse", "hit", "c")
MARKER = b"/* WPO table hit region */"
REUSE_MARKER = b"if (bender_native_table_get_reuse("
PROBE_FLAG = "-DBENDER_WPO_TABLE_HIT_PROBE"
COMMIT_LINE = re.compile(rb"wpo-table-hit commits=([1-9][0-9]*)\n")
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1"}
VERIFY_GC = dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1")
# Inclusive bounds for commits at the fixture's update sites in each process.
FIXTURE_HITS = {
    "add": (1, 32),
    "subtract": (1, 17),
    "miss": (0, 0),
    "prototype": (0, 0),
    "weak": (0, 0),
    "gc": (0, 16),
    "numeric": (1, 2),
    "callback": (0, 0),
}


def build_settings(arm):
    # Static `build --wpo --no-pgo --no-incremental` passes, with only the
    # table switches changing. The probe uses the same direct AOT pipeline.
    settings = dict(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_PGO="1",
                    BENDER_WPO_BUDGET="64", BENDER_WPO_INCREMENTAL="0")
    if arm in ("reuse", "hit"):
        settings["BENDER_WPO_TABLE_REUSE"] = "1"
    if arm == "hit":
        settings["BENDER_WPO_TABLE_HIT"] = "1"
    return settings


def run(work, argv, env, *, stdin=None):
    return subprocess.run(argv, cwd=work, env=env, stdin=stdin, capture_output=True, timeout=240)


def compile_image(work, name, argv, env, settings):
    result = run(work, argv, {**env, **settings}, stdin=subprocess.DEVNULL)
    log = work / f"{name}.build.log"
    log.write_bytes(result.stdout + result.stderr)
    if result.returncode:
        raise RuntimeError(f"{name}: build failed with exit {result.returncode}; see {log}")
    return dict(argv=argv, settings=settings, log=fingerprint(log), binary=fingerprint(work / name))


def build_native(work, name, source, arm, env, *, probe=False, compiler_settings=None):
    argv = [str(CLI), "--aot", str(source), *AOT_FLAGS, "-o", name]
    if probe:
        argv.extend(("--ldflags", PROBE_FLAG))
    settings = dict(build_settings(arm), **(compiler_settings or {}))
    build = compile_image(work, name, argv, env, settings)
    native = work / f"{name}-native/native.c"
    code = native.read_bytes()
    sites = code.count(MARKER)
    if bool(sites) != (arm == "hit"):
        raise ValueError(f"{name}: unexpected table-hit region count {sites}")
    reuse_sites = code.count(REUSE_MARKER)
    if source == SOURCE and arm in ("ordinary", "reuse") and bool(reuse_sites) != (arm == "reuse"):
        raise ValueError(f"{name}: unexpected table-reuse region count {reuse_sites}")
    return dict(build, source=fingerprint(source), native=fingerprint(native),
                launcher=fingerprint(work / f"{name}.c"),
                hit_sites=sites, reuse_sites=reuse_sites)


def recording_settings(work, name):
    return {"CC": str(work / "record-cc"), TRACE_ENV: str(work / f"{name}.compiler-argv")}


def build_hit_probe(work, hit, env):
    # Reuse the exact generated translation units; a fresh AOT run can reorder
    # the launcher's registry even when the workload and switches are identical.
    # AI-authored by OpenAI GPT-6.2 Sol Fast.
    trace = work / "hit.compiler-argv"
    timed = timed_compile(trace.read_bytes(), ROOT, env["CC"])
    hit["compiler_trace"] = fingerprint(trace)
    generated = {key: hit[key] for key in ("native", "launcher")}
    if any(fingerprint(Path(entry["path"])) != entry for entry in generated.values()):
        raise ValueError("hit: generated C changed before the probe recompile")

    replay = [timed[0], PROBE_FLAG, *timed[1:-1], "hit-probe"]
    settings = dict(hit["settings"], **recording_settings(work, "hit-probe"))
    probe = compile_image(work, "hit-probe", [settings["CC"], *replay[1:]], env, settings)
    trace = work / "hit-probe.compiler-argv"
    if compiler_invocations(trace.read_bytes()) != [replay]:
        raise ValueError("hit-probe: compiler trace does not match the requested replay")
    if any(fingerprint(Path(entry["path"])) != entry for entry in generated.values()):
        raise ValueError("hit: generated C changed during the probe recompile")
    if hit["binary"]["sha256"] == probe["binary"]["sha256"]:
        raise ValueError("hit-probe: expected distinct probe binary")
    return dict(probe, **generated, compiler_trace=fingerprint(trace),
                hit_sites=hit["hit_sites"], reuse_sites=hit["reuse_sites"])


def commit_counts(stderr, sites, label, *, native):
    lines = stderr.splitlines(keepends=True)
    if native and lines and re.fullmatch(REGISTRATION, lines[0]):
        lines.pop(0)
    counts = []
    for line in lines:
        match = COMMIT_LINE.fullmatch(line)
        if match is None:
            raise ValueError(f"{label}: unexpected stderr line: {line!r}")
        counts.append(int(match[1]))
    if len(counts) > sites:
        raise ValueError(f"{label}: {len(counts)} counter lines for {sites} probe sites")
    return counts


def launch(work, label, argv, env, expected, *, input_path=Path(os.devnull),
           native=False, sites=0, commits=(0, 0), timed=False):
    with input_path.open("rb") as stdin:
        start = time.perf_counter_ns()
        result = run(work, argv, env, stdin=stdin)
        elapsed_ms = (time.perf_counter_ns() - start) / 1_000_000
    stdout = work / f"{label}.out"
    stderr = work / f"{label}.err"
    stdout.write_bytes(result.stdout)
    stderr.write_bytes(result.stderr)
    if result.returncode or result.stdout != expected:
        raise ValueError(f"{label}: exit {result.returncode} or output differs; see {stdout} and {stderr}")
    counts = commit_counts(result.stderr, sites, label, native=native)
    total = sum(counts)
    minimum, maximum = commits
    if not minimum <= total <= maximum:
        raise ValueError(f"{label}: {total} commits outside [{minimum}, {maximum}]; see {stderr}")
    record = dict(argv=argv, exit=result.returncode, stdout=fingerprint(stdout), stderr=fingerprint(stderr))
    if sites:
        record.update(commits=total, commits_per_site=counts)
    if timed:
        record["process_ms"] = elapsed_ms
    return record


def linked_regression(work, env):
    work.mkdir()
    builds = {arm: build_native(work, arm, FIXTURE, arm, env, probe=True) for arm in ("reuse", "hit")}
    results = {}
    for mode, bounds in FIXTURE_HITS.items():
        expected = f"{mode} ok\n".encode()
        settings = {**env, **(VERIFY_GC if mode == "gc" else {})}
        results[mode] = {
            "vm": launch(work, f"vm-{mode}", [str(CLI), "--no-jit", str(FIXTURE), mode],
                         settings, expected),
            "reuse": launch(work, f"reuse-{mode}", ["./reuse", mode], settings, expected, native=True),
            "hit": launch(work, f"hit-{mode}", ["./hit", mode], settings, expected, native=True,
                          sites=builds["hit"]["hit_sites"], commits=bounds),
            "forced": launch(work, f"forced-{mode}", ["./hit", mode], {**settings, **FORCED},
                             expected, native=True, sites=builds["hit"]["hit_sites"]),
        }
    return dict(builds=builds, results=results, force_deopt=FORCED, gc_verification=VERIFY_GC)


def block_orders():
    # Rotate each arm through every process position and reverse both orders.
    for shift in range(len(ARMS)):
        arms = tuple(ARMS[(shift + offset) % len(ARMS)] for offset in (0, 1, 3, 2))
        yield [(n, arm) for n in SIZES for arm in arms]
        yield [(n, arm) for n in reversed(SIZES) for arm in reversed(arms)]


def summarize(blocks):
    summary = {}
    for n in SIZES:
        rows = [{r["arm"]: r["process_ms"] for r in block["runs"] if r["n"] == n} for block in blocks]
        if not rows:
            continue
        summary[n] = {
            "median_ms": {arm: statistics.median(row[arm] for row in rows) for arm in ARMS},
            "comparisons": {
                f"{arm}_vs_{baseline}": {
                    "wins": sum(row[arm] < row[baseline] for row in rows),
                    "median_paired_ratio": statistics.median(row[arm] / row[baseline] for row in rows),
                }
                for arm, baseline in (("reuse", "ordinary"), ("hit", "reuse"), ("hit", "ordinary"), ("hit", "c"))
            },
        }
    return summary


def measure(work, env, cc, verify_only):
    work.mkdir()
    inputs = {n: work / f"input.{n}.fa" for n in SIZES}
    shutil.copyfile(GAME / "expected/input.1000.fa", inputs[1000])
    write_verified_stdin(inputs[400000])
    expected = {n: path.read_bytes() for n, path in EXPECTED.items()}
    # Canonical THREE has 5*N bases and update-count is called for every
    # overlapping window at each width, including first insertions.
    limits = {n: sum(5 * n - width + 1 for width in WIDTHS) for n in SIZES}

    recorder = work / "record-cc"
    recorder.write_bytes(compiler_recorder(cc))
    recorder.chmod(0o700)
    builds = {
        arm: build_native(work, arm, SOURCE, arm, env,
                          compiler_settings=recording_settings(work, arm) if arm == "hit" else None)
        for arm in ARMS if arm != "c"
    }
    builds["c"] = dict(compile_image(work, "c", [cc, *C_FLAGS, str(C_SOURCE), "-o", "c", "-lm"], env, {}),
                       source=fingerprint(C_SOURCE), header=fingerprint(C_SOURCE.with_name("input.h")))
    probe = builds["hit-probe"] = build_hit_probe(work, builds["hit"], env)

    def sample(label, n, arm, *, forced=False, timed=False):
        argv = [str(CLI), "--no-jit", str(SOURCE)] if arm == "vm" else [f"./{arm}"]
        is_probe = arm == "hit-probe"
        record = launch(work, f"{label}-{arm}-{n}", argv, {**env, **(FORCED if forced else {})},
                        expected[n], input_path=inputs[n], native=arm not in ("vm", "c"),
                        sites=probe["hit_sites"] if is_probe else 0,
                        commits=(1, limits[n]) if is_probe and not forced else (0, 0), timed=timed)
        return dict(record, n=n, arm=arm)

    oracles = {n: sample("oracle", n, "vm") for n in SIZES}
    probes = {n: sample("check", n, "hit-probe") for n in SIZES}
    forced = sample("forced", SIZES[0], "hit-probe", forced=True)
    checks = [sample("check", n, arm) for n in SIZES for arm in ARMS]
    blocks = []
    if not verify_only:
        for i, order in enumerate(block_orders(), 1):
            before = os.getloadavg()
            runs = [sample(f"block-{i}", n, arm, timed=True) for n, arm in order]
            blocks.append(dict(load_before=before, runs=runs, load_after=os.getloadavg()))
    return dict(inputs={n: fingerprint(path) for n, path in inputs.items()},
                expected={n: fingerprint(path) for n, path in EXPECTED.items()}, update_limits=limits,
                 builds=builds, compiler_recorder=fingerprint(recorder),
                 oracles=oracles, probes=probes, forced=forced, checks=checks,
                blocks=blocks, summary=summarize(blocks))


def qualify(out, cc, args):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_"))}
    settings = dict(LC_ALL="C", CC=cc, BENDER_NO_PROFILE="1", BENDER_JIT="off",
                    BENDER_NUM_THREADS="1", BENDER_PATH=str(ROOT / "lib"),
                    BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))
    env.update(settings)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = subprocess.check_output([CLI, "-v"], env=env, text=True).strip()
    if not args.regression_only and (not revision.startswith(version.rsplit("-", 1)[-1])
                                     or subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT)):
        raise ValueError("benchmark requires a clean checkout and a matching clean build")
    (out / "cache").mkdir()
    toolchain = {p: fingerprint(ROOT / "build" / p) for p in ("bender", "bender.h", "libbender.a")}
    report = dict(authorship="AI-authored by OpenAI GPT-6.2 Sol Fast", revision=revision, bender=version,
                  platform=platform.platform(), c_compiler=subprocess.check_output([cc, "--version"], text=True),
                  environment=settings, toolchain=toolchain, force_deopt=FORCED)
    report["regression"] = linked_regression(out / "regression", env)
    print("PASS linked table-hit regression", flush=True)
    if not args.regression_only:
        panel = report["benchmark"] = measure(out / "k-nucleotide", env, cc, args.verify_only)
        print("K-nucleotide probe commits:", {n: r["commits"] for n, r in panel["probes"].items()})
        print("K-nucleotide process timings:", panel["summary"])
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="new directory for binaries, logs and results.json")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--verify-only", action="store_true", help="check both input sizes without timing")
    mode.add_argument("--regression-only", action="store_true", help="run only the linked fixture")
    args = parser.parse_args()
    if not args.out and not args.regression_only:
        parser.error("--out is required for the K-nucleotide panel")
    cc = shutil.which(os.environ.get("CC", "cc"))
    if cc is None:
        parser.error("CC must name a host C compiler executable")
    cc = str(Path(cc).absolute())
    if args.out:
        out = args.out.resolve()
        out.mkdir(parents=True)
        qualify(out, cc, args)
    else:
        with tempfile.TemporaryDirectory(prefix="wpo-table-hit-", dir=CLI.parent) as directory:
            qualify(Path(directory), cc, args)


if __name__ == "__main__":
    main()
