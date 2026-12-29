"""AI-authored differential for the macOS ARM64 build with DIRECT_JIT_LOOPS=1."""
import argparse
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/direct-jit-vector-update.ben"
REPORT = rb"^direct-vector-update: entries=(\d+) iterations=(\d+)$"
ENV = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_LANES="0",
           BENDER_JIT_VECTOR_UPDATE="1", BENDER_JIT_REPORT="1",
           BENDER_QUANTUM_REFILL="0", BENDER_SCHED_FAIRTICK="0")


def run(vm, case, hard_off=False, fixture=FIXTURE, args=(), **controls):
    env = {**ENV, "VECTOR_UPDATE_CASE": case, **controls}
    command = [vm, *(["--no-jit"] if hard_off else []), fixture, *args]
    result = subprocess.run(command, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, timeout=60, check=False)
    assert result.returncode == 0, (case, result.stderr.decode(errors="replace"))
    row = re.search(REPORT, result.stderr, re.M)
    return result, tuple(map(int, row.groups())) if row else None


def check(vm):
    admitted = ("f64", "f32", "array", "source", "unsigned-index", "break", "refuse-warm",
                "saved-pc", "quantum", "switch")
    refused = ("float-rounding", "float-fractional", "int-vector", "weak-array", "fractional-bound",
               "infinite-value", "profile")
    for case in (*admitted, *refused):
        oracle, oracle_counts = run(vm, case, hard_off=True)
        actual, counts = run(vm, case)
        assert oracle_counts is None and actual.stdout == oracle.stdout, (case, actual, oracle)
        assert counts is not None, (case, actual.stderr)
        if case in admitted:
            assert counts[1] > 0, (case, actual.stderr)
            if case == "switch":
                assert counts[1] == 6147 - 256 + 3 * 10, actual.stderr
        else:
            assert counts == (0, 0), (case, actual.stderr)
        print(f"{case}: {counts[0]} entries, {counts[1]} iterations")

    for layout in ("array", "f64", "f32"):
        fixture = ROOT / "test/fixtures/wpo-spec-result.ben"
        options = {"fixture": fixture, "args": (layout, "6147"), "BENDER_PATH": str(ROOT / "lib")}
        oracle, _ = run(vm, layout, hard_off=True, **options)
        actual, counts = run(vm, layout, BENDER_JIT_LOOPS="1", **options)
        assert actual.stdout == oracle.stdout and counts and counts[1] > 0, (layout, actual)

    assert run(vm, "array", BENDER_JIT_VECTOR_UPDATE="0", BENDER_JIT_LOOPS="1")[1] is None
    assert run(vm, "array", BENDER_NATIVE_FORCE_DEOPT="1")[1] == (0, 0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--guard-test", type=Path, help="linked test/c/test-jit-vector-update.c executable")
    options = parser.parse_args()
    if options.guard_test:
        subprocess.run([options.guard_test.resolve()], cwd=ROOT, env=ENV, check=True)
    check(options.vm.resolve())
