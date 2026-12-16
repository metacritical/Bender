"""AI-authored actual OSR check and paired, whole-process cost screen."""
import argparse
import os
from pathlib import Path
import re
import statistics
import subprocess

VM = Path("build/bender").resolve()
SRC = Path("test/fixtures/direct-jit-loop.ben").resolve()


def run(case, hard=False, timing=None, **controls):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(DIRECT_CASE=case, BENDER_NO_PROFILE="1", BENDER_JIT_LOOPS="1",
               BENDER_JIT_REPORT="0" if timing else "1", BENDER_QUANTUM_REFILL="0",
               BENDER_SCHED_FAIRTICK="0")
    env.update(controls)
    cmd = [VM, *(["--no-jit"] if hard else []), SRC]
    if timing:
        cmd = ["/usr/bin/time", "-l", "-o", timing, *cmd]
    p = subprocess.run(cmd, env=env, text=True, capture_output=True, timeout=30)
    if p.returncode:
        raise RuntimeError(p.stderr)
    m = re.search(r"^direct-loop: entries=(\d+) ops=(\d+)$", p.stderr, re.M)
    if hard or timing or env["BENDER_JIT_LOOPS"] == "0":
        assert m is None, p.stderr
    else:
        assert m, p.stderr
    return p.stdout.strip(), tuple(map(int, m.groups())) if m else None, p.stderr


def check():
    for case, expected, entries in (("normal", "32768", 3840), ("cross", "4294971392", 257),
                                    ("short", "16384", 0), ("profile", "32768", 0),
                                    ("quantum", "160002:800001", 119743)):
        oracle, _, _ = run(case, hard=True)
        result, actual, log = run(case)
        assert result == oracle == expected, (case, result, oracle, expected)
        assert actual == (entries, entries * 17), (case, actual, log)
        if case == "cross":
            assert "guard-misses=511 " in log, log
        print(case, result, actual)
    for case, expected, loops, leaves in (("step-loop", "32768", 3840, 0),
                                         ("step-leaf", "8", 0, 1)):
        oracle, _, _ = run(case, hard=True)
        result, actual, log = run(case)
        assert result == oracle == expected, (case, result, oracle, expected)
        assert actual == (loops, loops * 17), (case, actual, log)
        report = re.search(r"^auto-jit: compiled=\d+ entries=(\d+) ", log, re.M)
        assert report and int(report[1]) == loops + leaves, (case, log)
        print(case, result, actual, f"leaf entries={leaves}")
    assert run("normal", BENDER_NATIVE_FORCE_DEOPT="1")[:2] == ("32768", (0, 0))
    assert run("normal", BENDER_JIT_LOOPS="0")[:2] == ("32768", None)
    assert run("normal", BENDER_JIT_EARLY="1")[:2] == ("32768", (3840, 3840 * 17))


def measure(pairs, out, case, expected, counts):
    out.mkdir(parents=True, exist_ok=False)
    ratios = []
    assert run(case)[:2] == (expected, counts)
    for i in range(pairs):
        sample = {}
        for enabled in (i % 2, 1 - i % 2):
            log = out / f"{i}-{enabled}.time"
            assert run(case, timing=log, BENDER_JIT_LOOPS=str(enabled))[0] == expected
            sample[enabled] = []
            for label in ("instructions retired", "maximum resident set size"):
                items = re.findall(rf"^\s*(\d+)\s+{label}\s*$", log.read_text(), re.M)
                if len(items) != 1 or int(items[0]) <= 0:
                    raise ValueError(f"missing {label} in {log}")
                sample[enabled].append(int(items[0]))
        ratios.append([a / b for a, b in zip(sample[1], sample[0])])
    print(case, "median paired instructions, peak RSS:", *map(statistics.median, zip(*ratios)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pairs", type=int, default=0)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    check()
    if args.pairs:
        if not args.out or args.pairs < 2:
            parser.error("supply --out and at least two pairs")
        measure(args.pairs, args.out / "long", "measure", "8000000", (999744, 999744 * 17))
        measure(args.pairs, args.out / "short", "measure-short", "4000000", (0, 0))
