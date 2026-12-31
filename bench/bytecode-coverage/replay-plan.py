"""Build small, deterministic inputs for source-attributed dispatch witnesses.

These runs measure instruction reach, not performance. Workload discovery and
full program/peer comparisons have separate manifests. AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def baseline():
    plan = []

    def add(source, args=(), **extra):
        plan.append(dict(id=source.removeprefix("bench/").removesuffix(".ben").replace("/", "-"),
                         source=source, args=[str(a) for a in args], **extra))

    # Keep all three headers. The nucleotide workload seeks THREE; revcomp and
    # regex-redux consume the entire input and exercise different paths.
    fasta = ">ONE alpha\nAGCTAGCT\n>TWO beta\nGGTACCTT\n>THREE gamma\n" + "GGTATTTTAATTTATAGTAGTACGT\n" * 4
    games = {"binary-trees": 8, "fannkuch": 6, "fasta": 80, "mandelbrot": 24,
             "nbody": 16, "spectralnorm": 24}
    for src in sorted((ROOT / "bench/benchmarksgame").glob("*.ben")):
        name = src.stem.removesuffix("-tvec")
        args = [games[name]] if name in games else []
        add(str(src.relative_to(ROOT)), args, stdin="" if args else fasta)
    check = json.loads((ROOT / "bench/micro/extended/manifest.json").read_text())["benchmarks"]
    for name, meta in check.items():
        directory = ROOT / "bench/micro/extended" / name
        for src in sorted((directory / "bender").glob("*.ben")):
            args = {"nsieve": ["2"], "opensimplex": ["1"]}.get(name, meta["check"])
            cwd = {"cwd": str((directory / "data").relative_to(ROOT))} if name in ("json-serde", "sha256") else {}
            add(str(src.relative_to(ROOT)), args, **cwd)
    add("bench/spec-lisp-panel/panel.ben", [12, 3, 14, 3, 8, 3, 32, 3, 16, 3, 32, 3, 16, 3, 4, 3])
    add("bench/aot-loops/loops.ben", [32, 8])
    add("bench/array-length/loops.ben", [32])
    add("bench/array-length/control.ben", [32])
    add("bench/join-length/control.ben", [32])
    add("bench/pair-count/control.ben", [32])
    add("bench/cross-runtime/num-kernel.ben", [24])
    add("bench/cross-runtime/closure-load.ben", [32, 8])
    add("bench/ttfx-kernels/p1.ben", [32])
    # Stock replay retains all repetitions of the 1000-square product. A
    # portable Linux build can take much longer here than on macOS.
    add("bench/micro/upstream/bender/perf.ben", ["--pgo-replay"], timeout=1200)
    return plan


def supplement():
    return [dict(id="supplemental-runtime", source="bench/bytecode-coverage/supplemental-runtime.ben",
                 args=["replay", "128", "17"]),
            dict(id="supplemental-scalar", source="bench/bytecode-coverage/supplemental-scalar.ben",
                 args=["128", "checksum"])]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("group", choices=["baseline", "supplement"])
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.write_text(json.dumps(baseline() if args.group == "baseline" else supplement(), indent=2) + "\n")
