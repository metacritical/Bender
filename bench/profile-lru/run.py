#!/usr/bin/env python3
"""Run the AI-authored, opt-in Bender/C LRU profile or its untimed regression."""

import argparse
from collections import OrderedDict
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import platform
import shutil
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory

from variants import ARMS, BENDER_ARMS, LRU, bender_source, c_source
from lru_workload_trace import CASES, oracle, step
from qualification_runtime import ROOT, build_image, check_output, run

LANGUAGES = {
    "Bender": ("bender/lru.ben", bender_source, BENDER_ARMS),
    "C": ("c/lru.c", c_source, tuple(ARMS)),
}
TRACE_CASES = ((1, 0), *CASES)
CHECK_CASE = (100, 10000)
CC_FLAGS = ["-std=c99", "-O2", "-Wall", "-Wextra", "-Werror"]
CONTRASTS = (
    ("replay", "live"),
    ("dense", "replay"),
    ("reuse", "replay"),
    ("dense-reuse", "dense"),
    ("dense-reuse", "reuse"),
    ("records", "replay"),
)
TRIAL_ORDER = (*(f"{language}/{arm}" for arm in ARMS for language in LANGUAGES),
               "Bender/records")


def expected_receipt(size, iterations):
    """Check full-size hit/miss, final seeds and order without retaining the trace."""
    cache = OrderedDict()
    modulus = size * 10
    seed0, seed1, hits, inserts, evictions = 0, 1, 0, 0, 0
    for _ in range(iterations):
        seed0 = step(seed0)
        key = seed0 % modulus
        if key in cache:
            cache.move_to_end(key)
        else:
            if len(cache) == size:
                cache.popitem(last=False)
                evictions += 1
            cache[key] = None
            inserts += 1
        seed1 = step(seed1)
        key = seed1 % modulus
        if key in cache:
            hits += 1
            cache.move_to_end(key)
    totals = f"{hits}\n{iterations - hits}\n".encode("ascii")
    expected_file = LRU / "expected" / f"{size}_{iterations}_out"
    if expected_file.is_file() and totals != expected_file.read_bytes():
        raise ValueError(f"independent model differs from {expected_file}")
    order = ",".join(map(str, cache))
    receipt = totals + f"{seed0} {seed1}\n{order}\n".encode("ascii")
    return receipt, {"put_hits": iterations - inserts, "put_misses": inserts,
                     "get_hits": hits, "get_misses": iterations - hits, "evictions": evictions}


class Builds:
    def __init__(self, work, args):
        self.work, self.args = work, args
        cc = shutil.which(args.cc)
        if cc is None:
            raise ValueError(f"C compiler not found: {args.cc}")
        self.cc = str(Path(cc).absolute())
        self.env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
        self.env.update(LC_ALL="C", CC=self.cc, BENDER_JIT="off",
                        BENDER_NO_PROFILE="1", BENDER_LANES="0")
        # AOT locates its archives relative to the tools directory. Keep a
        # sibling checkout's CLI, tools and runtime archives together.
        if args.bender.parent.name == "build":
            self.env["BENDER_TOOLS"] = str(args.bender.parents[1] / "tools")
        for key in ("HOME", "TMPDIR", "XDG_CACHE_HOME", "BENDER_AOT_TEST_ROOT"):
            dest = work / key.lower()
            dest.mkdir()
            self.env[key] = str(dest)
        self.stock = {language: (LRU / source).read_text(encoding="utf-8")
                      for language, (source, _, _) in LANGUAGES.items()}
        self.sources = {}

    def build(self, language, arm, kind):
        _, transform, _ = LANGUAGES[language]
        stem = self.work / f"{language.lower()}-{arm}-{kind}"
        suffix = ".ben" if language == "Bender" else ".c"
        source = stem.with_suffix(suffix)
        stock = self.stock[language]
        code = stock if kind == "stock" else transform(
            stock, arm, trace=kind == "trace", timed=kind == "timed")
        data = code.encode("utf-8")
        source.write_bytes(data)
        self.sources[source.name] = sha256(data).hexdigest()
        if language == "C":
            subprocess.run([self.cc, *CC_FLAGS, source, "-o", stem], cwd=self.work,
                           env=self.env, check=True, capture_output=True, timeout=120)
            return [stem]
        if self.args.mode == "vm":
            return [self.args.bender, "--no-jit", source]
        build_image(self.args.bender, source, stem, self.work, self.env, self.args.mode == "native")
        return [stem]

    def execute(self, command, size, iterations):
        return run([*command, str(size), str(iterations)], self.work, self.env,
                   timeout=self.args.timeout)

    def metadata(self):
        return {
            "platform": platform.platform(),
            "machine": platform.machine(),
            "bender_path": self.args.bender.name,
            "bender_version": subprocess.check_output(
                [self.args.bender, "--version"], env=self.env, text=True, timeout=10).strip(),
            "bender_sha256": sha256(self.args.bender.read_bytes()).hexdigest(),
            "bender_mode": self.args.mode,
            "cc": self.cc,
            "cc_version": subprocess.check_output(
                [self.cc, "--version"], env=self.env, text=True, timeout=10).strip(),
            "cc_flags": CC_FLAGS,
            "source_sha256": self.sources,
        }


def preflight(builds, check):
    traces = {case: oracle(*case) for case in TRACE_CASES}
    want, _ = expected_receipt(*CHECK_CASE)
    for language, (_, _, arms) in LANGUAGES.items():
        stock = builds.build(language, "live", "stock")
        check_output(builds.execute(stock, *CHECK_CASE), b"".join(want.splitlines(keepends=True)[:2]),
                     f"{language} unmodified stock")
        for arm in arms:
            diagnostic = builds.build(language, arm, "trace")
            for case, trace in traces.items():
                check_output(builds.execute(diagnostic, *case), trace, f"{language}/{arm} trace {case}")
            if check:
                untimed = builds.build(language, arm, "untimed")
                check_output(builds.execute(untimed, *CHECK_CASE), want, f"{language}/{arm} receipt")
                check_output(builds.execute(untimed, 1, 0), b"0\n0\n0 1\n\n",
                             f"{language}/{arm} empty receipt")
    return {f"{size}/{n}": sha256(trace).hexdigest() for (size, n), trace in traces.items()}


def read_sample(result, want, label):
    header, _, receipt = result.stdout.partition(b"\n")
    check_output(subprocess.CompletedProcess(result.args, result.returncode, receipt, result.stderr),
                 want, label)
    values = tuple(map(float, header.split()))
    if len(values) != 2 or not all(math.isfinite(value) and value >= 0 for value in values):
        raise ValueError(f"{label}: invalid clock sample {header!r}")
    key_seconds, cache_seconds = values
    if (key_seconds == 0) != label.endswith("/live") or cache_seconds <= 0:
        raise ValueError(f"{label}: invalid phase duration {header!r}; use a larger workload")
    return {"key_generation_s": key_seconds, "cache_loop_s": cache_seconds}


def schedule(block):
    # Each arm executes once in a block. Alternate the whole order to limit
    # one directional drift; neither language races another child process.
    return TRIAL_ORDER if block % 2 == 0 else TRIAL_ORDER[::-1]


def contrast_summary(samples):
    contrasts = {}
    for language, (_, _, arms) in LANGUAGES.items():
        contrasts[language] = {}
        for numerator, denominator in CONTRASTS:
            if numerator in arms:
                ratios = [row[f"{language}/{numerator}"]["cache_loop_s"] /
                          row[f"{language}/{denominator}"]["cache_loop_s"] for row in samples]
                contrasts[language][f"{numerator}/{denominator}"] = median(ratios)
    return contrasts


def profile(builds, args, trace_sha256):
    want, counts = expected_receipt(args.size, args.iterations)
    commands = {f"{language}/{arm}": builds.build(language, arm, "timed")
                for language, (_, _, arms) in LANGUAGES.items() for arm in arms}
    samples = []
    loads = []
    for block in range(args.repeat + 1):
        row = {}
        block_load = {}
        for label in schedule(block):
            block_load[label] = os.getloadavg()[0]
            result = builds.execute(commands[label], args.size, args.iterations)
            row[label] = read_sample(result, want, label)
        if block:
            samples.append(row)
            loads.append(block_load)
    return {
        "scope": "opt-in diagnostic; no canonical scores",
        "build": builds.metadata(),
        "binary_sha256": {label: sha256(Path(cmd[0]).read_bytes()).hexdigest()
                          for label, cmd in commands.items()},
        "load1": loads,
        "size": args.size,
        "iterations": args.iterations,
        "excluded_warmup_blocks": 1,
        "trace_sha256": trace_sha256,
        "receipt_sha256": sha256(want).hexdigest(),
        "logical_counts": counts,
        "samples": [{"order": list(row), "seconds": row} for row in samples],
        "paired_cache_loop_ratios": contrast_summary(samples),
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--cc", default=os.getenv("CC", "cc"), help="C compiler executable")
    parser.add_argument("--mode", choices=("vm", "aot", "native"), default="native")
    parser.add_argument("--check", action="store_true", help="verify traces and receipts without clocks")
    parser.add_argument("--size", type=int, default=1000)
    parser.add_argument("--iterations", type=int, default=200000)
    parser.add_argument("--repeat", type=int, default=4, help="measured blocks after one warmup block")
    parser.add_argument("--timeout", type=int, default=240, help="per-process timeout in seconds")
    args = parser.parse_args(argv)
    args.bender = args.bender.resolve()
    if not args.bender.is_file() or not os.access(args.bender, os.X_OK):
        parser.error(f"Bender executable not found: {args.bender}")
    if not (1 <= args.size <= 100000 and 1 <= args.iterations <= 10000000
            and args.repeat > 0 and args.timeout > 0):
        parser.error("use size 1..100000, iterations 1..10000000, repeat > 0 and timeout > 0")
    try:
        with TemporaryDirectory(prefix="bender-profile-lru-") as temp:
            builds = Builds(Path(temp).resolve(), args)
            trace_sha256 = preflight(builds, args.check)
            if args.check:
                states = sum(2 * n for _, n in TRACE_CASES)
                print(f"LRU profile: {len(BENDER_ARMS) + len(ARMS)} arms; "
                      f"{states} exact operation states per arm; {args.mode} and C; no timing")
            else:
                print(json.dumps(profile(builds, args, trace_sha256), indent=2, allow_nan=False))
    except subprocess.CalledProcessError as exc:
        print(f"LRU profile failed: {exc}\n{(exc.stderr or b'').decode(errors='replace')}", file=sys.stderr)
        return 1
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        print(f"LRU profile failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
