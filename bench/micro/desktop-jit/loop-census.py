"""AI-authored built-in PGO census and source-mode JIT coverage check."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
GAME = REPO / "bench/benchmarksgame"
MICRO = HERE.parent
EXT = MICRO / "extended"
DRIVER = HERE / "loop-profile.ben"
REPORT = re.compile(rb"^direct-(loop|counted|scalar|fill): entries=(\d+) (?:ops|iterations)=(\d+)$", re.M)


def cases(out):
    yield "micro", MICRO / "upstream/bender/perf.ben", ["--pgo-replay"], None, REPO
    manifest = json.loads((EXT / "manifest.json").read_text())
    for name, spec in manifest["benchmarks"].items():
        entry = next(row for row in manifest["entries"] if row["id"] == f"{name}/bender")
        src = EXT / entry["src_dir"]
        cwd = Path(entry["cwd"].format(ext=EXT, src=src, out=out / f"extended-{name}"))
        yield f"extended-{name}", Path(entry["srcs"].format(src=src)), spec["check"], None, cwd
    yield ("extended-nbody-idiomatic", EXT / "nbody/bender/nbody-idiomatic.ben",
           ["1000"], None, EXT / "nbody")
    for name, arg in (("fasta", "1000"), ("binary-trees", "10"), ("mandelbrot", "200"),
                      ("nbody", "1000"), ("spectralnorm", "100"), ("fannkuch", "7"),
                      ("revcomp", None), ("k-nucleotide", None), ("regex-redux", None)):
        feed = GAME / "expected/input.1000.fa" if arg is None else None
        yield f"game-{name}", GAME / f"{name}.ben", [arg] if arg else [], feed, GAME


def read_edges(path):
    rows = []
    for line in path.read_text().splitlines():
        kind, source, line, name, *row = line.split("\t")
        if kind == "edge":
            latch, target, count = map(int, row[:3])
            if count:
                rows.append(dict(source=str(Path(source).relative_to(REPO))
                                 if Path(source).is_relative_to(REPO) else source,
                                 line=int(line), name=name, latch=latch, target=target,
                                 observations=count, ops=row[3].split(",")))
    return sorted(rows, key=lambda r: (-r["observations"] * (1 + r["latch"] - r["target"]),
                                       r["source"], r["line"], r["latch"]))


def census(vm, out, select):
    out.mkdir(parents=True, exist_ok=False)
    common = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    common.update(BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1", BENDER_LANES="0")
    summary = {}
    for name, source, args, feed, cwd in cases(out):
        if select and name not in select:
            continue
        if cwd.parent == out:
            cwd.mkdir()
        stdin = feed.read_bytes() if feed else b""
        raw_profile = out / f"{name}.tsv"
        modes = {
            "vm": (["--no-jit"], {}),
            "pgo": (["--no-jit", DRIVER], {"LOOP_PROFILE_OUT": str(raw_profile),
                                           "BENDER_PROFILE_WEAK_FUNC": "0"}),
            "jit": ([], {"BENDER_JIT_LOOPS": "1", "BENDER_JIT_REPORT": "1"}),
        }
        for mode, (prefix, env) in modes.items():
            p = subprocess.run([vm, *prefix, source, *args], cwd=cwd, input=stdin,
                               env={**common, **env}, capture_output=True, timeout=180)
            (out / f"{name}-{mode}.err").write_bytes(p.stderr)
            p.check_returncode()
            if mode == "vm":
                oracle = p.stdout
            elif p.stdout != oracle:
                (out / f"{name}-{mode}.out").write_bytes(p.stdout)
                raise ValueError(f"{name} {mode}: output differs from --no-jit")
        coverage = {k.decode(): [int(n), int(work)] for k, n, work in REPORT.findall(p.stderr)}
        if set(coverage) != {"loop", "counted", "scalar", "fill"}:
            raise ValueError("build with NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 on macOS ARM64")
        rows = read_edges(raw_profile)
        summary[name] = dict(source=str(source.relative_to(REPO)), args=args,
                             output_sha256=sha256(oracle).hexdigest(), coverage=coverage,
                             observed_backedges=len(rows), top_backedges=rows[:8])
        print(name, len(rows), coverage, flush=True)
    if select - summary.keys():
        raise ValueError(f"unknown workloads: {sorted(select - summary.keys())}")
    (out / "census.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=REPO / "build/bender")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("workloads", nargs="*")
    args = parser.parse_args()
    census(args.vm.resolve(), args.out.resolve(), set(args.workloads))
