"""Recompute application tables from published medians. AI-authored by OpenAI GPT-6.3 Astra."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from statistics import geometric_mean

ROOT = Path(__file__).resolve().parents[1]
REV = "163384f66d2e3fcc1070c1104042527e182cd00c"
LABELS = ["Bender", "Rust", "SBCL", "Clang -O2", "Clang -O3", "Ruby", "Ruby + YJIT"]
KEYS = ["bender", "rust", "sbcl", "clang2", "clang3", "ruby", "yjit"]
NAMES = ["FASTA", "Binary trees", "Mandelbrot", "Reverse complement", "K-nucleotide",
         "Regex-redux", "N-body", "Spectral norm", "Fannkuch"]
VARIANTS = {"fasta": ["rust", "sbcl"], "k-nucleotide": ["rust", "clang2", "clang3"],
            "fannkuch": ["rust"], "regex-redux": KEYS[1:]}


def tables():
    raw = (ROOT / "bench/results/applications-163384f66.json").read_text(encoding="utf-8")
    if sha256(raw.encode()).hexdigest() != "a3170ce615e379a298fbf2468cbe3cc9af330ec8a45a8d16fd533ea8c5731d92":
        raise ValueError("application medians changed")
    data = json.loads(raw)
    if data["columns"] != KEYS or data["revision"] != REV or data["rounds"] != 4:
        raise ValueError("unexpected application panel")
    programs = data["programs"]
    common = [n for n in programs if n not in VARIANTS]
    if len(common) != 5 or len(programs) != 9:
        raise ValueError("incomplete panel")
    for phase, title in [("matched", "Main inputs"), ("heldout", "Held-out sizes")]:
        yield "## " + title
        yield ""
        yield "| Program | Input | " + " | ".join(LABELS) + " | Bender rank |"
        yield "|---|" + "---:|" * 9
        for name, n in zip(NAMES + ["Common five"], [*programs, None], strict=True):
            if n:
                record = programs[n]
                variants = record["variants"]
                if variants != VARIANTS.get(n, []):
                    raise ValueError(f"{n}: changed comparability")
                values = record[phase]["median"]
                size = record[phase]["input"]
            else:
                variants, size = [], "—"
                values = [geometric_mean(programs[p][phase]["median"][i] for p in common)
                          for i in range(len(KEYS))]
            eligible = []
            cells = []
            for k, ms in zip(KEYS, values, strict=True):
                if k not in variants and k != "clang3":
                    eligible.append(ms)
                cells.append(f"{ms:,.3f}" + ("†" if k in variants else ""))
            rank = f"{1 + sorted(eligible).index(values[0])}/{len(eligible)}" if len(eligible) > 1 else "—"
            yield "| " + " | ".join([name, size, *cells, rank]) + " |"
        yield ""


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    result = "\n".join(tables())
    if args.check:
        text = (ROOT / "docs/benchmarks.md").read_text(encoding="utf-8")
        if text.count(result) != 1 or text.count("| Program | Input |") != 2:
            raise SystemExit("Regenerate the tables with python3 bench/application_report.py")
        print("Verified 126 application medians, common means and public ranks at " + REV[:9])
    else:
        print(result)
