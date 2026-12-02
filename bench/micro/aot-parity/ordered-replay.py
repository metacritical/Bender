"""AI-authored differential and paired kernel-floor screen from a normal_check proof."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import statistics
import subprocess
import time

from small_check import records

HERE = Path(__file__).resolve().parent
PRODUCTS = {"trace.gram", "trace.square", "trace.fourth"}


def run(proof, out, julia, pairs):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    inputs = proof / "original-phases.inputs"
    expected = proof / "original-phases.traces"
    products = out / "ordered-products.bin"
    p_count = 0
    with products.open("xb") as f:
        for label, bits in records(proof / "oracle.bin"):
            if label in PRODUCTS:
                assert len(bits) in (800, 3200)
                f.write(bits)
                p_count += 1
    assert p_count == 6000 and products.stat().st_size == 12_000_000
    env = {k:v for k,v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "JULIA_"))}
    env.update(BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_TVEC="1", JULIA_NUM_THREADS="1",
               OPENBLAS_NUM_THREADS="1", BENDER_SMALL_DIAG_PHASE="replay",
               BENDER_SMALL_MATRIX_MODULE=str(proof / "small-original.so"))
    cmd = [julia, "--startup-file=no", "--threads=1,0", "--math-mode=ieee", HERE / "julia-ordered.jl",
           inputs, expected, products, "1"]
    def digest(p):
        return sha256(p.read_bytes()).hexdigest()
    def launch(args):
        start = time.monotonic()
        stdout = subprocess.check_output(args, env=env, text=True, timeout=120)
        return stdout.splitlines(), time.monotonic() - start
    values = {"trace_sha256": digest(expected), "products_sha256": digest(products)}
    expected_lines = [f"{k},{v}" for k,v in values.items()]
    assert launch([*cmd,"exact"])[0] == expected_lines
    arms = {"julia": [*cmd,"sample"], "bender": [proof / "original-phases-aot"]}
    rows = []
    for i in range(pairs):
        row = {}
        for arm in (tuple(arms) if i % 2 == 0 else tuple(arms)[::-1]):
            lines, wall = launch(arms[arm])
            if arm == "julia":
                tag, ns = lines[0].split(",")
                assert tag == "sample_ns" and lines[1:] == expected_lines
                row[arm] = dict(warm_ms=int(ns)/1e6, process_s=wall)
            else:
                tag, sec, tasks, polls, minors = lines[0].split(",")
                assert len(lines) == 1 and tag == "sample"
                row[arm] = dict(warm_ms=float(sec)*1000, process_s=wall, tasks=int(tasks),
                                polls=int(polls), minor_collections=int(minors))
        rows.append(row)
    obs = dict(authorship="AI-authored ordered replay and diagnostics, not suite scoring",
               checked_product_matrices=p_count, checked_product_scalars=1_500_000,
               checked_trace_values=2000, **values, input_sha256=digest(inputs),
               bender_aot_sha256=digest(arms["bender"][0]),
               module_sha256=digest(proof/"small-original.so"), blocks=rows)
    if rows:
        obs["median_warm_ms"] = {a:statistics.median(r[a]["warm_ms"] for r in rows) for a in arms}
    (out / "ordered-replay.json").write_text(json.dumps(obs, indent=2)+"\n")
    print(obs.get("median_warm_ms", "untimed complete product and trace comparison passed"))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("normal_proof", type=Path)
    p.add_argument("new_output", type=Path)
    p.add_argument("--julia", default="julia")
    p.add_argument("--pairs", type=int, default=0, help="default is untimed exactness only")
    a = p.parse_args()
    if a.pairs < 0 or a.pairs % 2:
        p.error("pairs must be even and nonnegative")
    run(a.normal_proof.resolve(), a.new_output.resolve(), a.julia, a.pairs)
