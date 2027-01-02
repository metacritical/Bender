"""Recompute application tables from published medians. AI-authored by OpenAI GPT-6.3 Astra."""
import argparse
import csv
from hashlib import sha256
import json
from math import isfinite
from pathlib import Path
from statistics import geometric_mean, median

ROOT = Path(__file__).resolve().parents[1]
REV = "163384f66d2e3fcc1070c1104042527e182cd00c"
PREVIOUS = "e52cc71ea133fe639b4929bfc9301576e9060cab"
CURRENT = "15a83767decf466883f1873ac6d00b71d9c86a0f"
CURRENT_HASH = "0a761b9a23230fcca7951808f3989b87020ead547b9314d8942e0f6fe43bc1a3"
NATIVE = ["bender", "rust", "clang2", "clang3"]
LABELS = ["Bender", "Rust", "SBCL", "Clang -O2", "Clang -O3", "Ruby", "Ruby + YJIT"]
KEYS = ["bender", "rust", "sbcl", "clang2", "clang3", "ruby", "yjit"]
NAMES = ["FASTA", "Binary trees", "Mandelbrot", "Reverse complement", "K-nucleotide",
         "Regex-redux", "N-body", "Spectral norm", "Fannkuch"]
VARIANTS = {"fasta": ["rust", "sbcl"], "k-nucleotide": ["rust", "clang2", "clang3"],
            "fannkuch": ["rust"], "regex-redux": KEYS[1:]}
PHASES = [("main", "Main inputs"), ("small", "Small inputs")]


def panel(revision, digest, keys, rounds):
    raw = (ROOT / f"bench/results/applications-{revision[:9]}.json").read_text(encoding="utf-8")
    if sha256(raw.encode()).hexdigest() != digest:
        raise ValueError(f"{revision}: application medians changed")
    data = json.loads(raw)
    if (data["columns"] != keys or data["revision"] != revision or data["rounds"] != rounds
            or data["units"] != "ms" or data["statistic"] != "median"):
        raise ValueError("unexpected application panel")
    programs = data["programs"]
    if revision == CURRENT and (data["aligned_rounds"] != 12 or
                                data["aligned_columns"] != ["bender", "rust", "rust-aligned"]):
        raise ValueError("unexpected alternate Rust session")
    for name, record in programs.items():
        if revision != CURRENT:
            record["main"] = record.pop("matched")
            record["small"] = record.pop("heldout")
        if record["variants"] != [k for k in VARIANTS.get(name, []) if k in keys]:
            raise ValueError(f"{name}: changed comparability")
        for phase, _ in PHASES:
            values = record[phase]["median"]
            if len(values) != len(keys) or not all(isfinite(v) and v > 0 for v in values):
                raise ValueError(f"{name}: invalid timing")
            aligned_values = record[phase].get("aligned_median", [])
            expected = 3 if revision == CURRENT and name in VARIANTS else 0
            if len(aligned_values) != expected or not all(isfinite(v) and v > 0 for v in aligned_values):
                raise ValueError(f"{name}: invalid alternate timings")
    return programs


def tables(programs, keys, earlier=""):
    common = [n for n in programs if n not in VARIANTS]
    if len(common) != 5 or len(programs) != 9:
        raise ValueError("incomplete panel")
    for phase, title in PHASES:
        yield "### " + earlier + " " + title.lower() if earlier else "## " + title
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


def aligned(programs):
    yield "| Size | Program | Bender | Rust variant | Rust aligned | Bender time change vs aligned |"
    yield "|---|---|---:|---:|---:|---:|"
    for phase, title in PHASES:
        ratios = []
        for label, (name, rec) in zip(NAMES, programs.items(), strict=True):
            if name not in VARIANTS:
                continue
            b, original, peer = rec[phase]["aligned_median"]
            ratios.append(b / peer)
            yield f"| {title} | {label} | {b:.3f} | {original:.3f} | {peer:.3f} | {b / peer - 1:+.2%} |"
        yield f"| {title} | Geometric mean change | — | — | — | {geometric_mean(ratios) - 1:+.2%} |"


def wave(game=False):
    yield "| Session | Runtime | Spawn ms | Handoff ms | Total ms | Process ms | Peak RSS MiB |"
    yield "|---|---|---:|---:|---:|---:|---:|"
    sessions = [
        ("game-fibers", 5, "6649eb42ca3733a5f9354f5c8e92ef3071eb323a12e5d4bbd86b00559a97fd67"),
        ("game-actors", 2, "af829e0e52b14b18b69c8291477b3954b81c205bc2b36b312594c8f8c058fee8")
    ] if game else [
        ("refresh", 11, "7453e9abb65ca99445a225122800db6c346e5e237b89f2e2d8340f11ab45b1c0"),
        ("production", 3, "bdc1660a393ba3613caa92afd11aa9d04e9d64da487af3ad12b0eb635c6c9c86")
    ]
    rounds = 10 if game else 5
    for session, count, digest in sessions:
        data = (ROOT / f"bench/results/wave-3d85e8dc6-{session}.csv").read_text(encoding="utf-8")
        if sha256(data.encode()).hexdigest() != digest:
            raise ValueError("wave measurements changed")
        groups = {}
        for row in csv.DictReader(data.splitlines()):
            if row["ok"] != "True" or row["exit"] != "0" or row["hops"] != "1000000" or row["guard"]:
                raise ValueError("invalid wave trial")
            groups.setdefault(row["runtime"], []).append(row)
        if len(groups) != count:
            raise ValueError("missing wave configuration")
        for name, rows in groups.items():
            if [int(r["block"]) for r in rows] != list(range(1, rounds + 1)):
                raise ValueError("incomplete wave blocks")
            if game:
                positions = [int(r["position"]) for r in rows]
                if sorted(positions) != sorted(list(range(1, count + 1)) * (rounds // count)):
                    raise ValueError("unbalanced wave positions")
                for other, peers in groups.items():
                    if other != name and sum(p < int(q["position"]) for p, q in
                                             zip(positions, peers, strict=True)) != rounds // 2:
                        raise ValueError("unbalanced wave order")
            spawn, handoff, total, wall, rss = [median(float(r[k]) for r in rows)
                for k in ("spawn_ms", "wave_ms", "total_ms", "wall_ms", "peak_rss_bytes")]
            digits = 1 if game else 0
            yield (f"| {session} | {name} | {spawn:,.{digits}f} | {handoff:,.{digits}f} | {total:,.{digits}f} | "
                   f"{wall:,.1f} | {rss / 1048576:,.1f} |")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    old = panel(REV, "a3170ce615e379a298fbf2468cbe3cc9af330ec8a45a8d16fd533ea8c5731d92", KEYS, 4)
    previous = panel(PREVIOUS, "1d1013681eb3b0ab0cdc881e276beb12d55b33eab035f5dc909e99c31fb07c6c", NATIVE, 8)
    new = panel(CURRENT, CURRENT_HASH, NATIVE, 10)
    if list(new) != list(old) or list(previous) != list(old):
        raise ValueError("program list changed")
    for n in new:
        for phase, _ in PHASES:
            for field in ("input", "stdout_sha256"):
                if not new[n][phase][field] == old[n][phase][field] == previous[n][phase][field]:
                    raise ValueError(f"{n}: {field} changed")
    blocks = {"comparisons": comparisons(new), "current": tables(new, NATIVE),
              "aligned": aligned(new), "game-wave": wave(True), "wave": wave(),
              "previous": tables(previous, NATIVE, "Previous"),
              "earlier": tables(old, KEYS, "Earlier")}
    path = ROOT / "docs/benchmarks.md"
    text = path.read_text(encoding="utf-8")
    updated = text
    for key, lines in blocks.items():
        start, end = f"<!-- {key} -->", f"<!-- /{key} -->"
        before, tail = updated.split(start)
        _, after = tail.split(end)
        updated = before + start + "\n\n" + "\n".join(lines).rstrip() + "\n\n" + end + after
    if args.check:
        if text != updated or text.count("| Program | Input |") != 6:
            raise SystemExit("Regenerate the tables with python3 bench/application_report.py --write")
        print("Verified 96 current and 198 earlier medians, 140 wave trials, comparisons, means and ranks")
    elif args.write:
        path.write_text(updated, encoding="utf-8")
    else:
        print(updated)
