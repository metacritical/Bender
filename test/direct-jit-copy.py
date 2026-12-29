"""AI-authored CLI and --dev image regression for macOS ARM64 DIRECT_JIT_LOOPS=1."""
import argparse
from itertools import zip_longest
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/direct-jit-copy.ben"
REPORT = rb"^direct-copy: entries=(\d+) iterations=(\d+)$"
PROFILE = rb"^jit-profile: (J1:[0-9a-f]{32}(?::[0-9a-f]+)+\.)$"
SEEDED = rb"^jit-seeded: entries=(\d+)$"
ENV = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1",
           BENDER_LANES="0", BENDER_NUM_THREADS="1", BENDER_TIMESLICE="0",
           BENDER_QUANTUM_REFILL="0", BENDER_SCHED_FAIRTICK="0", BENDER_JIT_REPORT="1")
COPY = dict(BENDER_JIT_LOOPS="1", BENDER_JIT_ARRAY_COPY="1")
VERIFY_GC = dict(BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1", BENDER_HEAP_VERIFY="1")


def run(argv, work, case="normal", timeout=60, **settings):
    env = dict(ENV, DIRECT_COPY_CASE=case, TMPDIR=str(work), XDG_CACHE_HOME=str(work / "cache"))
    env.update(settings)
    result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, timeout=timeout, check=False)
    assert result.returncode == 0, (argv, case, settings, result.returncode,
                                    result.stderr.decode(errors="replace"))
    return result


def counts(result):
    rows = re.findall(REPORT, result.stderr, re.M)
    assert len(rows) <= 1, result.stderr
    return tuple(map(int, rows[0])) if rows else None


def compare(actual, oracle, label):
    assert counts(oracle) is None, oracle.stderr
    assert oracle.stdout, (label, "empty VM oracle")
    if actual.stdout != oracle.stdout:
        lines = zip_longest(actual.stdout.splitlines(keepends=True),
                            oracle.stdout.splitlines(keepends=True))
        for index, (got, expected) in enumerate(lines, 1):
            if got != expected:
                raise AssertionError(f"{label}, output line {index}: got {got!r}, VM {expected!r}")
    return counts(actual)


def positive(result, oracle, label):
    observed = compare(result, oracle, label)
    assert observed and 0 < observed[0] <= observed[1], (label, result.stderr)
    return observed


def check_cli(vm, work):
    command = [vm, FIXTURE]
    normal = run([vm, "--no-jit", FIXTURE], work)
    seen = {"normal": positive(run(command, work, **COPY), normal, "normal")}
    for case in ("warm", "mixed-source", "mixed-destination", "short", "source-bounds", "destination-growth",
                 "weak-source", "weak-destination", "same-array", "aliased-slot", "quantum", "gc"):
        extra = VERIFY_GC if case == "gc" else {}
        oracle = run([vm, "--no-jit", FIXTURE], work, case, **extra)
        result = run(command, work, case, **COPY, **extra)
        seen[case] = compare(result, oracle, case)
        assert seen[case] is not None, (case, result.stderr)
        entries, iterations = seen[case]
        assert 0 <= entries <= iterations and bool(entries) == bool(iterations), (case, result.stderr)

    warm = seen["warm"]
    assert warm[0] > 0, seen
    for case in ("mixed-source", "mixed-destination"):
        assert warm[1] < seen[case][1] < seen["normal"][1], seen
    assert seen["quantum"][1] > warm[1] and seen["gc"][1] > warm[1], seen
    for case in ("source-bounds", "destination-growth", "weak-source", "weak-destination"):
        assert seen[case] == warm, (case, seen)
    assert seen["short"] == seen["aliased-slot"] == (0, 0), seen
    print("CLI copy counters (entries, iterations):", seen)

    for settings in (dict(BENDER_JIT_LOOPS="1"),
                     dict(COPY, BENDER_JIT_ARRAY_COPY="0"),
                     dict(COPY, BENDER_JIT_LOOPS="0"),
                     dict(COPY, BENDER_NATIVE_FORCE_DEOPT="1")):
        result = run(command, work, **settings)
        observed = compare(result, normal, settings)
        expected = (0, 0) if "BENDER_NATIVE_FORCE_DEOPT" in settings else None
        assert observed == expected, (settings, result.stderr)
    return normal


def check_image(vm, work, cli_oracle):
    image = work / "copy-image"
    run([vm, "build", FIXTURE, "--dev", "--no-incremental", "-o", image], work, timeout=180)
    command = [image]
    oracle = run(command, work, **COPY, BENDER_JIT="off")
    assert compare(oracle, cli_oracle, "image VM") is None, oracle.stderr

    trained = run(command, work, **COPY, BENDER_JIT_TRAIN="1")
    trained_counts = positive(trained, oracle, "trained image growth")
    profiles = re.findall(PROFILE, trained.stderr, re.M)
    assert len(profiles) == 1 and re.findall(SEEDED, trained.stderr, re.M) == [b"0"], trained.stderr
    profile = profiles[0].decode("ascii")

    seeded = run(command, work, **COPY, BENDER_JIT_PROFILE=profile)
    seeded_counts = positive(seeded, oracle, "seeded image growth")
    assert seeded_counts[1] > trained_counts[1], (trained_counts, seeded.stderr)

    # This workload cannot publish an unseeded copy plan. Seeding has to
    # execute the copy body, rather than just recording a profile match.
    short_oracle = run(command, work, "short", **COPY, BENDER_JIT="off")
    cold = run(command, work, "short", **COPY)
    assert compare(cold, short_oracle, "cold short image") == (0, 0), cold.stderr
    short = run(command, work, "short", **COPY, BENDER_JIT_PROFILE=profile)
    short_counts = positive(short, short_oracle, "seeded short image")
    assert short_counts[1] == 36, short.stderr  # The VM executes iteration zero.
    assert re.findall(SEEDED, short.stderr, re.M) == [str(short_counts[0]).encode()], short.stderr

    # The last element poisons every proposed batch. Same-image feedback
    # must never let the compiler skip the live guard.
    bad_oracle = run(command, work, "short-infinite", **COPY, BENDER_JIT="off")
    bad = run(command, work, "short-infinite", **COPY, BENDER_JIT_PROFILE=profile)
    assert compare(bad, bad_oracle, "seeded infinite source") == (0, 0), bad.stderr
    assert re.findall(SEEDED, bad.stderr, re.M) == [b"0"], bad.stderr

    forced = run(command, work, **COPY, BENDER_JIT_PROFILE=profile, BENDER_NATIVE_FORCE_DEOPT="1")
    assert compare(forced, oracle, "seeded image forced fallback") == (0, 0), forced.stderr
    print("Image copy counters (entries, iterations):",
          {"trained": trained_counts, "seeded": seeded_counts, "seeded short": short_counts})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=ROOT / "build/bender")
    args = parser.parse_args()
    vm = args.vm.resolve()
    with TemporaryDirectory(prefix="bender-direct-copy-") as directory:
        work = Path(directory)
        check_image(vm, work, check_cli(vm, work))
