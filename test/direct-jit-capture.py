"""AI-authored captured-bound differential for macOS ARM64 --dev images."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/direct-jit-capture.ben"
GAME = ROOT / "bench/benchmarksgame"
SCALAR = rb"^direct-scalar: entries=(\d+) iterations=(\d+)$"
PROFILE = rb"^jit-profile: (J1:[0-9a-f]{32}(?::[0-9a-f]+)+\.)$"
ENV = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0",
           BENDER_LANES="0", BENDER_NUM_THREADS="1", BENDER_QUANTUM_REFILL="0",
           BENDER_SCHED_FAIRTICK="0")


def build(vm, temp, name, source, *flags):
    out = temp / name
    subprocess.run([vm, "build", source, "--dev", "--no-incremental", *flags, "-o", out],
                   cwd=temp, env={**ENV, "XDG_CACHE_HOME": str(temp / "cache")},
                   check=True, timeout=180)
    return out


def run(exe, case="", args=(), **settings):
    env = dict(ENV, DIRECT_CAPTURE_CASE=case, BENDER_JIT_LOOPS="1",
               BENDER_JIT_CAPTURE_BOUND="1", BENDER_JIT_REPORT="1")
    p = subprocess.run([exe, *args], cwd=exe.parent, env={**env, **settings}, capture_output=True,
                       stdin=subprocess.DEVNULL, timeout=60)
    assert p.returncode == 0, (case, p.stdout, p.stderr)
    row = re.search(SCALAR, p.stderr, re.M)
    return p, tuple(map(int, row.groups())) if row else None


def check(vm, temp):
    exe = build(vm, temp, "capture", FIXTURE)
    hard = build(vm, temp, "capture-off", FIXTURE, "--no-jit")
    for case, expected in (("live", (5, 28)), ("short", (0, 0)), ("tiny", (1, 14)),
                           ("open", (1, 14)), ("refuse", (0, 0)),
                           ("break", (1, 14)), ("quantum", None)):
        actual, counts = run(exe, case)
        oracle, oracle_counts = run(hard, case)
        assert actual.stdout == oracle.stdout and oracle_counts is None, (case, actual, oracle)
        if case == "live":
            assert actual.stdout.splitlines()[1] == b"8 7.5 false 30 false -9993", actual.stdout
        if expected is None:
            assert counts and counts[1] > 14, (case, actual.stderr)
        else:
            assert counts == expected, (case, actual.stderr, expected)
        print(f"{case}: {counts}")

    trained, counts = run(exe, "live", BENDER_JIT_TRAIN="1")
    profiles = re.findall(PROFILE, trained.stderr, re.M)
    assert counts == (5, 28) and len(profiles) == 1, trained.stderr
    seeded, counts = run(exe, "short", BENDER_JIT_PROFILE=profiles[0].decode())
    assert seeded.stdout == run(hard, "short")[0].stdout and counts == (2, 11), seeded.stderr
    assert re.findall(rb"^jit-seeded: entries=(\d+)$", seeded.stderr, re.M) == [b"2"], seeded.stderr
    refused, counts = run(exe, "refuse", BENDER_JIT_PROFILE=profiles[0].decode())
    assert counts == (0, 0), refused.stderr

    for env, expected in (({"BENDER_JIT_CAPTURE_BOUND": "0"}, (0, 0)),
                          ({"BENDER_JIT_LOOPS": "0"}, None),
                          ({"BENDER_NATIVE_FORCE_DEOPT": "1"}, (0, 0))):
        actual, counts = run(exe, "live", **env)
        assert actual.stdout == trained.stdout and counts == expected, (env, actual.stderr)

    mandel = build(vm, temp, "mandelbrot", GAME / "mandelbrot.ben")
    expected = (GAME / "expected/mandelbrot.200.out").read_bytes()
    off, counts = run(mandel, args=("200",), BENDER_JIT_CAPTURE_BOUND="0")
    assert off.stdout == expected and counts == (0, 0), off.stderr
    on, counts = run(mandel, args=("200",))
    assert on.stdout == expected and counts and all(counts), on.stderr
    print(f"mandelbrot --dev: {counts}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=ROOT / "build/bender")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="jit-capture-", dir=ROOT / "build") as directory:
        check(options.vm.resolve(), Path(directory))
