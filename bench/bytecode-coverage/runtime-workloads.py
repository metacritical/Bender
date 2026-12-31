#!/usr/bin/env python3
"""Capture the supplemental runtime panel using an existing VM and compiled SBCL.

python3 -B bench/bytecode-coverage/runtime-workloads.py --out /path/to/fresh/evidence
The two listings, separate-process correctness replays and per-sample raw timers
are retained. Times are seconds inside each language, including the checksum.
Only the two VM dispatch rows form a noop/control pair. SBCL calculates their
shared recurrence; the fiber peer models its message protocol with continuations.
No cross-runtime timing ratios are inferred. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BEN = HERE / "supplemental-runtime.ben"
LISP = HERE / "supplemental-runtime.lisp"
NAMES = ("records", "lazy-routes", "scratch", "dispatch-control", "dispatch-noop", "fibers")


def oracle(n, seed):
    """Read the protocol arithmetically, without modeling a VM or running Lisp."""
    scratch = dispatch = seed
    records = lazy = fibers = 0
    for i in range(n):
        x = (seed + 7 * i) % 4096
        label = ("Id:" if x % 2 else "id:") + str(x)
        records += 3 * x + 5 * (x + 2) + x % 16 + sum(j * ord(c) for j, c in enumerate(label, 1))
        lazy += 2 * x + (13 if i % 2 else 2)
        scratch = (17 * scratch + i + 3) % 4096
        dispatch = (13 * dispatch + i) % 4096
        request = x + 1
        # reply = 3*x + (x+2) + 11; cancel payload = x+9; rejection = x.
        fibers += (13 * request + 46, 4 * request + 34, 5 * request + 3)[i % 3]
    return dict(zip(NAMES, (records, lazy, scratch, dispatch, dispatch, fibers)))


def run(out, label, argv, env):
    with (out / (label + ".out")).open("wb") as stdout, (out / (label + ".err")).open("wb") as stderr:
        subprocess.run(argv, cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                       stderr=stderr, timeout=180, check=True)
    return (out / (label + ".out")).read_text()


def check(text, mode, n, seed, expected):
    observed = {}
    for line in text.splitlines():
        columns = line.split("\t")
        if len(columns) != (6 if mode == "time" else 5):
            raise ValueError(f"malformed {mode} line: {line!r}")
        op, name, size, key, checksum, *timer = columns
        if op != mode or int(size) != n or int(key) != seed or name in observed:
            raise ValueError(f"unexpected {mode} result: {line!r}")
        if timer and not (math.isfinite(float(timer[0])) and float(timer[0]) >= 0):
            raise ValueError(f"invalid timer: {line!r}")
        observed[name] = int(checksum)
    if observed != expected:
        raise ValueError(f"{mode} mismatch for N={n}, seed={seed}: {observed} != {expected}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="new directory for evidence, outside source")
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender")
    parser.add_argument("--sbcl", default="sbcl")
    parser.add_argument("--n", type=int, default=8191)
    parser.add_argument("--seed", type=int, default=17)
    parser.add_argument("--samples", type=int, default=3)
    args = parser.parse_args()
    if not (1 <= args.n <= 1000000 and 0 <= args.seed <= 4095 and args.samples >= 1):
        parser.error("expected N in 1..1000000, seed in 0..4095 and at least one sample")
    sbcl = shutil.which(args.sbcl)
    if not sbcl:
        parser.error("SBCL not found: " + args.sbcl)
    vm = str(args.bender.resolve(strict=True))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_PATH=str(ROOT / "lib"),
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_LANES="0", BENDER_NUM_THREADS="1")
    run(out, "bender-version", [vm, "-v"], env)
    run(out, "sbcl-version", [sbcl, "--version"], env)
    sb = [sbcl, "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive"]
    fasl = out / "supplemental-runtime.fasl"
    # Pass literal paths through environment values, not an interpolated Lisp form.
    env.update(PANEL_SOURCE=str(LISP), PANEL_FASL=str(fasl))
    compile_form = ('(multiple-value-bind (file warnings failure) '
                    '(compile-file (sb-ext:posix-getenv "PANEL_SOURCE") '
                    ':output-file (sb-ext:posix-getenv "PANEL_FASL")) '
                    '(declare (ignore warnings)) (assert (and file (not failure))))')
    run(out, "sbcl-compile", [*sb, "--eval", compile_form], env)

    def command(engine, mode, n, seed):
        if engine == "bender":
            return [vm, "--no-jit", str(BEN), mode, str(n), str(seed)]
        return [*sb, "--load", str(fasl), "--eval", f'(supplemental-runtime:run-panel "{mode}" {n} {seed})']

    cases = dict.fromkeys([(4, 17), (9, 4095), (args.n, args.seed)])
    engines = ("bender", "sbcl")
    expected = {(n, seed): oracle(n, seed) for n, seed in cases}
    for engine in engines:
        run(out, engine + "-disasm", command(engine, "list", args.n, args.seed), env)
        for n, seed in cases:
            text = run(out, f"{engine}-replay-{n}-{seed}", command(engine, "replay", n, seed), env)
            check(text, "replay", n, seed, expected[n, seed])
    for sample in range(args.samples):
        for engine in (engines if sample % 2 == 0 else reversed(engines)):
            text = run(out, f"{engine}-time-{sample + 1}", command(engine, "time", args.n, args.seed), env)
            check(text, "time", args.n, args.seed, expected[args.n, args.seed])
    result = {"n": args.n, "seed": args.seed, "samples": args.samples, "bender": vm, "sbcl": sbcl,
              "unit": "seconds", "checksums": expected[args.n, args.seed],
              "cases": [{"n": n, "seed": seed, "expected": expected[n, seed]} for n, seed in cases]}
    (out / "verified.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"Verified {len(NAMES)} rows on Bender and compiled SBCL; raw listings, replays and times: {out}")


if __name__ == "__main__":
    main()
