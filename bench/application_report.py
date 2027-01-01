"""Recompute application tables from published medians. AI-authored by OpenAI GPT-6.3 Astra."""
import argparse
from hashlib import sha256
import json
from math import isfinite
from pathlib import Path
from statistics import geometric_mean

ROOT = Path(__file__).resolve().parents[1]
REV = "163384f66d2e3fcc1070c1104042527e182cd00c"
CURRENT = "e52cc71ea133fe639b4929bfc9301576e9060cab"
CURRENT_HASH = "1d1013681eb3b0ab0cdc881e276beb12d55b33eab035f5dc909e99c31fb07c6c"
NATIVE = ["bender", "rust", "clang2", "clang3"]
LABELS = ["Bender", "Rust", "SBCL", "Clang -O2", "Clang -O3", "Ruby", "Ruby + YJIT"]
KEYS = ["bender", "rust", "sbcl", "clang2", "clang3", "ruby", "yjit"]
NAMES = ["FASTA", "Binary trees", "Mandelbrot", "Reverse complement", "K-nucleotide",
         "Regex-redux", "N-body", "Spectral norm", "Fannkuch"]
VARIANTS = {"fasta": ["rust", "sbcl"], "k-nucleotide": ["rust", "clang2", "clang3"],
            "fannkuch": ["rust"], "regex-redux": KEYS[1:]}
PHASES = [("matched", "Main inputs"), ("heldout", "Held-out sizes")]


def panel(revision, digest, keys, rounds):
    raw = (ROOT / f"bench/results/applications-{revision[:9]}.json").read_text(encoding="utf-8")
    if sha256(raw.encode()).hexdigest() != digest:
        raise ValueError(f"{revision}: application medians changed")
    data = json.loads(raw)
    if (data["columns"] != keys or data["revision"] != revision or data["rounds"] != rounds
            or data["units"] != "ms" or data["statistic"] != "median"):
        raise ValueError("unexpected application panel")
    programs = data["programs"]
    for name, record in programs.items():
        if record["variants"] != [k for k in VARIANTS.get(name, []) if k in keys]:
            raise ValueError(f"{name}: changed comparability")
        for phase, _ in PHASES:
            values = record[phase]["median"]
            if len(values) != len(keys) or not all(isfinite(v) and v > 0 for v in values):
                raise ValueError(f"{name}: invalid timing")
    return programs


def tables(programs, keys, earlier=False):
    common = [n for n in programs if n not in VARIANTS]
    if len(common) != 5 or len(programs) != 9:
        raise ValueError("incomplete panel")
    for phase, title in PHASES:
        yield "### Earlier " + title.lower() if earlier else "## " + title
        yield ""
        yield "| Program | Input | " + " | ".join(LABELS[KEYS.index(k)] for k in keys) + " | Bender rank |"
        yield "|---|" + "---:|" * (len(keys) + 2)
        for name, n in zip(NAMES + ["Common five"], [*programs, None], strict=True):
            if n:
                record = programs[n]
                variants = record["variants"]
                values = record[phase]["median"]
                size = record[phase]["input"]
            else:
                variants, size = [], "—"
                values = [geometric_mean(programs[p][phase]["median"][i] for p in common)
                          for i in range(len(keys))]
            eligible = []
            cells = []
            for k, ms in zip(keys, values, strict=True):
                if k not in variants and k != "clang3":
                    eligible.append(ms)
                cells.append(f"{ms:,.3f}" + ("†" if k in variants else ""))
            rank = f"{1 + sorted(eligible).index(values[0])}/{len(eligible)}" if len(eligible) > 1 else "—"
            yield "| " + " | ".join([name, size, *cells, rank]) + " |"
        yield ""


def comparisons(programs):
    yield "| Inputs | Comparison | Programs | Bender ms | Peer ms | Bender time change | Bender wins |"
    yield "|---|---|---:|---:|---:|---:|---:|"
    for phase, title in PHASES:
        for i, k in enumerate(NATIVE[1:], 1):
            pairs = [r[phase]["median"] for r in programs.values() if k not in r["variants"]]
            b = geometric_mean(row[0] for row in pairs)
            peer = geometric_mean(row[i] for row in pairs)
            wins = sum(row[0] < row[i] for row in pairs)
            yield (f"| {title} | {LABELS[KEYS.index(k)]} | {len(pairs)} | {b:,.3f} | {peer:,.3f} "
                   f"| {b / peer - 1:+.2%} | {wins}/{len(pairs)} |")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    old = panel(REV, "a3170ce615e379a298fbf2468cbe3cc9af330ec8a45a8d16fd533ea8c5731d92", KEYS, 4)
    new = panel(CURRENT, CURRENT_HASH, NATIVE, 8)
    if list(new) != list(old):
        raise ValueError("program list changed")
    for n in new:
        for phase, _ in PHASES:
            for field in ("input", "stdout_sha256"):
                if new[n][phase][field] != old[n][phase][field]:
                    raise ValueError(f"{n}: {field} changed")
    blocks = ["\n".join(comparisons(new)), "\n".join(tables(new, NATIVE)),
              "\n".join(tables(old, KEYS, earlier=True))]
    if args.check:
        text = (ROOT / "docs/benchmarks.md").read_text(encoding="utf-8")
        if any(text.count(block) != 1 for block in blocks) or text.count("| Program | Input |") != 4:
            raise SystemExit("Regenerate the tables with python3 bench/application_report.py")
        print("Verified 72 current and 126 earlier medians, comparisons, means and public ranks")
    else:
        print("\n\n".join(blocks))
