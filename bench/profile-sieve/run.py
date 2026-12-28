"""AI-authored diagnostic for fiber and stackless coroutine sieve dataflow."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = HERE / "sieve.ben"
FIXTURE = ROOT / "bench/micro/extended/coro-prime-sieve/expected/1500_out"
ARMS = ("fiber", "closure", "flat", "fiber-prebuilt", "closure-prebuilt")
FIBER_ARMS = ("fiber", "fiber-prebuilt")
WORK_FIELDS = ("candidates", "modulo_tests", "pulls", "deliveries", "stages", "trial_checksum")
MODULUS = 16_777_213


class ProfileError(Exception):
    pass


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run_env(audit):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_")) and key != "SIEVE_PROFILE_AUDIT"}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_LANES="0",
               SIEVE_PROFILE_AUDIT="1" if audit else "0")
    return env


def reference(primes):
    """Use the canonical prime prefix to replay the expected trial sequence."""
    last = primes[-1] if primes else 0
    checksum = trials = trial_checksum = seen = 0
    for candidate in range(2, last + 1):
        for index in range(seen):
            prime = primes[index]
            trials += 1
            trial_checksum = (257 * trial_checksum + 3 * candidate + prime) % MODULUS
            if candidate % prime == 0:
                break
        else:
            if candidate != primes[seen]:
                raise ProfileError(f"canonical prefix disagrees at candidate {candidate}")
            seen += 1
            checksum = (257 * checksum + candidate) % MODULUS
    if seen != len(primes):
        raise ProfileError("canonical prefix contains a rejected candidate")
    return {
        "primes": seen, "last_prime": last, "prime_checksum": checksum,
        "candidates": max(0, last - 1), "modulo_tests": trials,
        "stages": seen + 1, "trial_checksum": trial_checksum,
    }


def validate_output(stdout, arm, primes, expected, audit):
    lines = stdout.splitlines()
    try:
        found, last, checksum, elapsed, *counts = lines[0].split()
        output = (int(found), int(last), int(checksum))
        seconds = float(elapsed)
        work = dict(zip(WORK_FIELDS, map(int, counts)))
        emitted = [int(line) for line in lines[1:]]
    except (IndexError, ValueError):
        raise ProfileError(f"{arm}: malformed receipt") from None
    if len(counts) != len(WORK_FIELDS) or not math.isfinite(seconds) or seconds < 0:
        raise ProfileError(f"{arm}: malformed receipt")
    if output != (expected["primes"], expected["last_prime"], expected["prime_checksum"]):
        raise ProfileError(f"{arm}: prime count, last prime or checksum mismatch: {output}")
    if audit:
        expected_pulls = 0 if arm == "flat" else expected["primes"] + expected["modulo_tests"]
        expected_work = {field: expected[field] for field in WORK_FIELDS if field in expected}
        expected_work.update(pulls=expected_pulls, deliveries=expected_pulls)
        if emitted != primes or work != expected_work or seconds != 0:
            raise ProfileError(f"{arm}: audit mismatch: work={work}, expected={expected_work}, "
                               f"prime_output_matches={emitted == primes}, seconds={seconds}")
        work["fiber_transfers"] = 2 * work["pulls"] if arm in FIBER_ARMS else 0
    elif emitted or any(work.values()):
        raise ProfileError(f"{arm}: timing build unexpectedly enabled audit output")
    return work, seconds


def invoke(command, *, env, timeout, cwd=ROOT, measure=False):
    start = time.perf_counter_ns() if measure else None
    result = subprocess.run(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, timeout=timeout)
    process_seconds = (time.perf_counter_ns() - start) / 1e9 if measure else None
    if result.returncode:
        raise ProfileError(f"{' '.join(map(str, command))} exited {result.returncode}:\n"
                           f"{result.stdout}{result.stderr}")
    return result, process_seconds


def prepare_command(args, directory, audit):
    if args.engine == "vm":
        return [args.bender, "-R", SOURCE], None
    image = directory / ("audit" if audit else "timed")
    build_root = args.bender.parent.parent
    env = run_env(audit)
    env["BENDER_TOOLS"] = str(build_root / "tools")
    invoke([args.bender, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo",
            "-o", image], env=env, timeout=args.timeout, cwd=build_root)
    return [image], digest(image)


def collect(args, fixture, audit_command, timing_command):
    cases = []
    for n in args.sizes:
        primes = fixture[:n]
        expected = reference(primes)
        work = {}
        for arm in ARMS:
            result, _ = invoke([*audit_command, arm, str(n), FIXTURE], env=run_env(True),
                               timeout=args.timeout)
            if result.stderr:
                raise ProfileError(f"{arm} audit emitted stderr:\n{result.stderr}")
            work[arm], _ = validate_output(result.stdout, arm, primes, expected, audit=True)
        cases.append({"n": n, "expected": expected, "work": work})

    if not args.blocks:
        return cases
    for case in cases:
        n = case["n"]
        samples = []
        # A warmup per arm, followed by sequential blocks with rotated arm order.
        for block in range(-1, args.blocks):
            offset = max(0, block) % len(ARMS)
            for arm in ARMS[offset:] + ARMS[:offset]:
                load = os.getloadavg()[0]
                result, process_seconds = invoke([*timing_command, arm, str(n), FIXTURE],
                                                 env=run_env(False), timeout=args.timeout, measure=True)
                if result.stderr:
                    raise ProfileError(f"{arm} timing run emitted stderr:\n{result.stderr}")
                _, seconds = validate_output(result.stdout, arm, [], case["expected"], audit=False)
                if block >= 0:
                    samples.append({"block": block, "arm": arm, "load1": load, "kernel_seconds": seconds,
                                    "process_seconds": process_seconds})
        case["samples"] = samples
        case["median_kernel_seconds"] = {
            arm: statistics.median(row["kernel_seconds"] for row in samples if row["arm"] == arm)
            for arm in ARMS
        }
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender",
                        help="path to a built Bender")
    parser.add_argument("--engine", choices=("vm", "aot"), default="vm",
                        help="source VM or native AOT image (hybrid, with VM fallback)")
    parser.add_argument("--sizes", type=int, nargs="+", default=[100],
                        help="distinct prime counts from 0 through 1500 (default: 100)")
    parser.add_argument("--blocks", type=int, default=0,
                        help="sequential timing blocks per size (default: 0, audit only)")
    parser.add_argument("--timeout", type=int, default=120,
                        help="seconds allowed per child process, including AOT builds")
    args = parser.parse_args()
    if (not all(0 <= n <= 1500 for n in args.sizes)
            or len(set(args.sizes)) != len(args.sizes)):
        parser.error("--sizes must contain distinct integers from 0 through 1500")
    if args.blocks < 0 or args.timeout < 1:
        parser.error("--blocks must be nonnegative and --timeout must be positive")
    args.bender = args.bender.resolve()
    if not args.bender.is_file() or not os.access(args.bender, os.X_OK):
        parser.error(f"Bender executable not found: {args.bender}")
    if args.engine == "aot" and not (args.bender.parent.parent / "tools").is_dir():
        parser.error("--engine aot requires Bender at <checkout>/build/bender with its tools tree")

    try:
        version, _ = invoke([args.bender, "--version"], env=run_env(False), timeout=args.timeout)
        fixture = [int(line) for line in FIXTURE.read_text().splitlines()]
        if len(fixture) != 1500:
            raise ProfileError(f"unexpected canonical fixture length: {len(fixture)}")
        with tempfile.TemporaryDirectory(prefix="profile-sieve-") as tmp:
            directory = Path(tmp)
            audit_command, audit_hash = prepare_command(args, directory, audit=True)
            timing_command, timing_hash = (prepare_command(args, directory, audit=False)
                                           if args.blocks else (None, None))
            cases = collect(args, fixture, audit_command, timing_command)
        report = {
            "schema": 1, "engine": args.engine, "host": platform.platform(),
            "bender": args.bender.name, "bender_version": version.stdout.strip(),
            "bender_sha256": digest(args.bender), "source_sha256": digest(SOURCE),
            "canonical_fixture_sha256": digest(FIXTURE), "blocks": args.blocks, "cases": cases,
        }
        if audit_hash:
            report["aot_sha256"] = {"audit": audit_hash, "timed": timing_hash}
        print(json.dumps(report, indent=2))
    except (OSError, ValueError, ProfileError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"profile-sieve: {error}\n")


if __name__ == "__main__":
    main()
