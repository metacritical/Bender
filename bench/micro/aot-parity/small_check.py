"""AI-authored exact differential on the canonical 1,000 Bender trials."""

import argparse
import hashlib
import itertools
import os
from pathlib import Path
import subprocess

from small import HERE, REPO, build_module, replace_once, transform

SUITE = REPO / "bench/micro/upstream/bender/perf.ben"
ROW_OFFSETS = REPO / "bench/micro/matrix-index/index.patch"


def helpers(source):
    start = source.index("(defn fill-rand! ")
    end = source.index("(def blas-lib ", start)
    return source[start:end]


def instrument(source):
    source = replace_once(source, r"^  tr\)$", """\
  (matrix-record "trace.gram" g)
  (matrix-record "trace.square" g2)
  (matrix-record "trace.fourth" g4)
  tr)""")
    source = replace_once(source, r'^(    \(put w it .* 10\)\))\)$\n  \(/ \(sample-std v\) \(mean v\)\)\)$', r"""\1
    (matrix-record "trial.a" a)
    (matrix-record "trial.b" b)
    (matrix-record "trial.c" c)
    (matrix-record "trial.d" d)
    (matrix-record "trial.P" P)
    (matrix-record "trial.Q" Q)
    (matrix-record "trial.normal-state" st)
    (matrix-bytes "trial.rng" (marshal rng)))
  (matrix-record "stats.v" v)
  (matrix-record "stats.w" w)
  (def sv (sample-std v)) (def mv (mean v))
  (def sw (sample-std w)) (def mw (mean w))
  (matrix-record "stats.both" [sv mv (/ sv mv) sw mw (/ sw mw)])
  (matrix-record "stats.next-normal" [(randn! st rng)])
  (matrix-record "stats.next-cache" st)
  (matrix-record "stats.next-uniform" [(math/rng-uniform rng)])
  (/ sv mv))""")
    return (HERE / "small-exact.ben").read_text().replace("# MATRIX_HELPERS\n", source)


def records(path):
    with path.open("rb") as f:
        while line := f.readline():
            label, size = line.decode("ascii").split()
            body = f.read(int(size))
            if len(body) != int(size):
                raise ValueError(f"{path}: truncated {label}")
            yield label, body


def compare(ref, candidate):
    for i, (a, b) in enumerate(itertools.zip_longest(records(ref), records(candidate))):
        if a != b:
            label = a[0] if a else "<extra record>"
            raise ValueError(f"{candidate.name}: mismatch against {ref.name} at record {i}: {label}")


def run(bender, script, env):
    subprocess.run([bender, script], cwd=REPO, env=env, check=True, timeout=120)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("output", type=Path, help="new directory for module, scripts and traces")
    ap.add_argument("--bender", type=Path, default=REPO / "build/bender")
    ap.add_argument("--module", type=Path, help="reuse a module already built for this host")
    opts = ap.parse_args()
    output = opts.output.resolve()
    bender = opts.bender.resolve()
    output.mkdir()
    module = opts.module.resolve() if opts.module else output / "small.so"
    if not opts.module:
        build_module(module, os.environ.get("CC", "cc"))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_SMALL_MATRIX_MODULE=str(module), BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1")

    ref = output / "canonical.bin"
    row_offsets = subprocess.check_output(["patch", "-s", "-o", "-", SUITE, ROW_OFFSETS], text=True)
    for name, source in (("canonical", SUITE.read_text()), ("row-offset", row_offsets)):
        for candidate in (False, True):
            stem = name + ("-small" if candidate else "")
            script = output / (stem + ".ben")
            data = output / (stem + ".bin")
            script.write_text(instrument(helpers(transform(source) if candidate else source)))
            settings = {**env, "BENDER_SMALL_MATRIX_TRACE": str(data)}
            if candidate:
                settings["BENDER_SMALL_MATRIX_CANDIDATE"] = "1"
            run(bender, script, settings)
            if data != ref:
                compare(ref, data)

    oracle = list(records(ref))
    labels = [label for label, _ in oracle]
    assert labels.count("trial.rng") == labels.count("trial.normal-state") == 1000
    assert labels.count("trace.gram") == labels.count("trace.square") == labels.count("trace.fourth") == 2000
    assert len(dict(oracle)["stats.v"]) == len(dict(oracle)["stats.w"]) == 8000
    assert dict(oracle)["zero.left"] == bytes.fromhex("0000000000000080")
    assert dict(oracle)["zero.product"] == bytes(8)
    print(f"{len(oracle)} records match across canonical/row-offset and both small ports; "
          f"sha256={hashlib.sha256(ref.read_bytes()).hexdigest()}", flush=True)
    fair = output / "fair.ben"
    fair.write_text((HERE / "small.ben").read_text() + "\n" + (HERE / "small-fair.ben").read_text())
    run(bender, fair, env)


if __name__ == "__main__":
    main()
