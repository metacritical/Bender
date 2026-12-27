#!/usr/bin/env python3
"""AI-authored Phase 8.5 probe for post-generation native C build jobs."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-vector.ben"
LABELS = ("launcher", "native")
SAMPLE_INTERVAL_S = 0.01
CC_RECORDER = """#!/bin/sh
for arg do
    if [ "$arg" = "$WPO_JOBS_LAUNCHER" ]; then
        (set -C; printf '%s\\0' "$WPO_JOBS_CC" "$@" > "$WPO_JOBS_ARGV") || exit 1
        break
    fi
done
export CC="$WPO_JOBS_CC"
exec "$WPO_JOBS_CC" "$@"
"""


@dataclass(frozen=True)
class NativeCommand:
    compile_prefix: tuple[str, ...]
    sources: tuple[str, str]
    link_tail: tuple[str, ...]

    @classmethod
    def from_stock(cls, argv, output):
        launcher = f"{output}.c"
        native = f"{output}-native/native.c"
        try:
            pos = argv.index(launcher)
        except ValueError:
            raise ValueError("AOT compiler command is missing the launcher") from None
        if (
            pos < 1
            or len(argv) < pos + 5
            or argv[pos + 1] != native
            or Path(argv[pos + 2]).name != "libbender.a"
            or argv[-2:] != ["-o", str(output)]
        ):
            raise ValueError("unsupported AOT compiler command layout")
        return cls(tuple(argv[:pos]), (launcher, native), tuple(argv[pos + 2:-2]))

    def compile(self, stage):
        return tuple(
            (label, (*self.compile_prefix, "-c", source, "-o", str(stage / f"{label}.o")))
            for label, source in zip(LABELS, self.sources)
        )

    def link(self, stage, output):
        objects = tuple(str(stage / f"{label}.o") for label in LABELS)
        return ("link", (*self.compile_prefix, *objects, *self.link_tail, "-o", str(output)))


class BuildFailure(RuntimeError):
    def __init__(self, failures):
        self.failures = failures
        super().__init__("\n".join(
            f"{label}: exit {status}\n{diagnostic}".rstrip()
            for label, status, diagnostic in failures
        ))


def sample_rss(groups, stop):
    """Sample the combined RSS of the active compiler process groups in KiB."""
    peak = snapshots = max_groups = 0
    while not stop.is_set():
        table = subprocess.check_output(["/bin/ps", "-axo", "pgid=,rss="], text=True)
        totals = dict.fromkeys(groups, 0)
        for row in table.splitlines():
            pgid, rss = map(int, row.split())
            if pgid in totals:
                totals[pgid] += rss
        peak = max(peak, sum(totals.values()))
        max_groups = max(max_groups, sum(rss > 0 for rss in totals.values()))
        snapshots += 1
        stop.wait(SAMPLE_INTERVAL_S)
    return {"sampled_peak_rss_kib": peak, "rss_snapshots": snapshots,
            "max_sampled_active_groups": max_groups}


def run_batch(jobs, cwd, env):
    """Launch a batch and report any failures in input order."""
    started = time.perf_counter()
    children = []
    with ExitStack() as stack:
        stop = threading.Event()
        sampler = stack.enter_context(ThreadPoolExecutor(max_workers=1))
        try:
            for label, argv in jobs:
                log = stack.enter_context(tempfile.TemporaryFile())
                try:
                    child = subprocess.Popen(
                        argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=log,
                        stderr=subprocess.STDOUT, start_new_session=True,
                    )
                except OSError as exc:
                    raise RuntimeError(f"{label}: could not launch {argv[0]}: {exc}") from exc
                children.append((label, child, log))
            rss = sampler.submit(sample_rss, {child.pid for _, child, _ in children}, stop)
            for _, child, _ in children:
                child.wait()
            elapsed = time.perf_counter() - started
        finally:
            stop.set()
            for _, child, _ in children:
                if child.returncode is None:
                    try:
                        os.killpg(child.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    child.wait()
        failures = []
        for label, child, log in children:
            if child.returncode:
                log.seek(0)
                failures.append((label, child.returncode, log.read().decode(errors="replace")))
        if failures:
            raise BuildFailure(failures)
        return {"stages": [label for label, _ in jobs], "wall_s": elapsed, **rss.result()}


def build(command, jobs, output, cwd, env):
    if jobs not in (1, 2):
        raise ValueError("only one or two compiler jobs are supported")
    # Stage all outputs on the destination filesystem. A failed compile or
    # partial link cannot replace an existing output.
    with tempfile.TemporaryDirectory(prefix=".native-jobs-", dir=output.parent) as directory:
        stage = Path(directory)
        compiles = command.compile(stage)
        batches = [(compile_job,) for compile_job in compiles] if jobs == 1 else [compiles]
        candidate = stage / "image"
        phases = [run_batch(batch, cwd, env) for batch in batches]
        phases.append(run_batch((command.link(stage, candidate),), cwd, env))
        objects = {label: (stage / f"{label}.o").read_bytes() for label in LABELS}
        candidate.replace(output)
    return objects, {
        "jobs": jobs,
        "wall_s": sum(phase["wall_s"] for phase in phases),
        "sampled_peak_rss_kib": max(phase["sampled_peak_rss_kib"] for phase in phases),
        "phases": phases,
    }


def run_checked(argv, cwd, env):
    result = subprocess.run(argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL, capture_output=True)
    if result.returncode:
        log = (result.stdout + result.stderr).decode(errors="replace")
        raise RuntimeError(f"{argv[0]}: exit {result.returncode}\n{log}".rstrip())
    return result


def stock_build(bender, fixture, includes, cc, work, cwd, env):
    output = work / "stock"
    recorder = work / "record-cc"
    recorder.write_text(CC_RECORDER)
    recorder.chmod(0o700)
    record_path = work / "stock.argv"
    record_env = dict(env, CC=str(recorder), WPO_JOBS_CC=cc,
                      WPO_JOBS_LAUNCHER=f"{output}.c", WPO_JOBS_ARGV=str(record_path))
    argv = [bender, "--aot", fixture, "--native", "--no-auto-pgo", "--no-jit"]
    for include in includes:
        argv.extend(("--include", include))
    run_checked([*argv, "-o", output], cwd, record_env)
    if not record_path.is_file():
        raise RuntimeError("the stock AOT driver did not invoke CC with the launcher")
    stock_argv = [os.fsdecode(arg) for arg in record_path.read_bytes().split(b"\0")[:-1]]
    return output, stock_argv


def compare(bender, fixture, includes, cc, pairs, args, work, cwd, env):
    stock, stock_argv = stock_build(bender, fixture, includes, cc, work, cwd, env)
    command = NativeCommand.from_stock(stock_argv, stock)
    oracle = run_checked([stock, *args], cwd, env)
    report = {
        "fixture": str(fixture),
        "includes": [str(path) for path in includes],
        "program_args": args,
        "host": platform.platform(),
        "compiler_version": run_checked([cc, "--version"], cwd, env).stdout.decode(errors="replace").strip(),
        "stock_argv": stock_argv,
        "source_sha256": {label: hashlib.sha256(Path(path).read_bytes()).hexdigest()
                          for label, path in zip(LABELS, command.sources)},
        "stdout_sha256": hashlib.sha256(oracle.stdout).hexdigest(),
        "stderr_sha256": hashlib.sha256(oracle.stderr).hexdigest(),
        "runs": [],
    }
    baseline = None
    output = work / "candidate"
    for pair in range(pairs):
        for jobs in ((1, 2) if pair % 2 == 0 else (2, 1)):
            objects, measurement = build(command, jobs, output, cwd, env)
            if baseline is None:
                baseline = objects
            for label in LABELS:
                if objects[label] != baseline[label]:
                    raise RuntimeError(f"{label}: object bytes differ for jobs={jobs}, pair={pair + 1}")
            actual = run_checked([output, *args], cwd, env)
            if (actual.stdout, actual.stderr) != (oracle.stdout, oracle.stderr):
                raise RuntimeError(f"program output differs for jobs={jobs}, pair={pair + 1}")
            report["runs"].append({"pair": pair + 1, **measurement})
    report["object_sha256"] = {label: hashlib.sha256(data).hexdigest()
                              for label, data in baseline.items()}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path, nargs="?", default=FIXTURE)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--include", action="append", type=Path, default=[])
    parser.add_argument("--arg", action="append", default=[])
    parser.add_argument("--pairs", type=int, default=1)
    options = parser.parse_args()
    if sys.platform not in ("darwin", "linux"):
        parser.error("the process-group RSS sampler requires macOS or Linux")
    if options.pairs < 1:
        parser.error("--pairs must be positive")
    cc = shutil.which(options.cc)
    if cc is None:
        parser.error(f"compiler executable not found: {options.cc}")
    cc = os.path.abspath(cc)
    env = dict(os.environ, CC=cc, BENDER_TOOLS=str(ROOT / "tools"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off")
    cwd = Path.cwd()
    # Use the checkout's ignored build directory for transient AOT artifacts.
    try:
        with tempfile.TemporaryDirectory(prefix="wpo-native-jobs-", dir=ROOT / "build") as directory:
            report = compare(options.bender.resolve(), options.fixture.resolve(),
                             [path.resolve() for path in options.include], cc, options.pairs,
                             options.arg, Path(directory), cwd, env)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"{parser.prog}: {exc}\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
