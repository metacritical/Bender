"""Verify the interleaved revision comparisons, then render their tables.

Run from a checkout with Python 3.10+. AI-authored by OpenAI GPT-6.3 Astra.
"""
from argparse import ArgumentParser
import csv
from itertools import permutations
import json
from math import isfinite, isclose
from pathlib import Path
import re
from statistics import geometric_mean, median

import stage1_report as stage1
import wpo_game_progress as game
from wpo_game_progress import require
from wpo_revision_pair import ARMS
import wpo_revision_probes as probes


DATA = game.ROOT / "bench/results"
FIRST = "c18ee622a0f67745da99b5c28b69b91934dbbfa4"
SECOND = "3ec1a423f61755b6d4c4b36330fe2d9f27dde206"
THIRD = "4c22f9112b4c9d0e415284564f711fbd49560853"
CURRENT = DATA / f"stage1-{THIRD[:9]}"
SWITCHES = [*stage1.FLAGS, "TABLE_HIT", "I32_WRITERS"]


def summarize(samples, orders, label):
    require(len(samples) == len(orders), f"{label}: sample count")
    for sample, order in zip(samples, orders):
        require(tuple(sample) == order and all(type(n) is int and n > 0 for n in sample.values()),
                f"{label}: order or timing")
    return {a: median(row[a] for row in samples[1:]) / 1e6 for a in orders[0]}


def control(report, label, arm):
    record = report[label]
    order = ("wpo", arm)
    samples = record["ns"]
    med = summarize(samples, [order, *([order, order[::-1]] * 3)], label)
    require(record["median_ms"] == med, f"{label}: median")
    wins = sum(row[arm] < row["wpo"] for row in samples[1:])
    change = med[arm] / med["wpo"] - 1
    return f'{med["wpo"]:.3f} | {med[arm]:.3f} | {change:+.1%} | {wins}/6 |'


def aggregates(report):
    """Recompute like-for-like ratios within a session, including the two subsets."""
    times = {n: c["median_ms"] for n, c in report["cases"].items()}
    label = " → ".join(report["tools"][arm]["revision"][:9] for arm in ARMS[:2])
    for group, names in (("All nine", times), ("Without Fannkuch", [n for n in times if n != "fannkuch"]),
                         ("Five compute programs", stage1.FIVE)):
        old, new = (geometric_mean(times[n][a] / times[n]["c"] for n in names) for a in ARMS[:2])
        yield f"| {label} | {group} | {old:.3f}× | {new:.3f}× | {new/old-1:+.1%} |"


def wave_rows():
    """Keep historical actor setup separate from VM-local fibers and handoff."""
    with (DATA / "wave-refresh-ccdb102e0/milliseconds.csv").open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    for key, label in (("bender-fibers-native-aot", "Bender fibers, native AOT"),
                       ("bender-fibers-off", "Bender fibers, JIT off"),
                       ("bender-procs-routed-11", "Bender actors, 11 worker lanes requested"),
                       ("go", "Go, GOMAXPROCS=1"), ("erlang", "Erlang, one scheduler"),
                       ("rust-tokio", "Rust, current-thread Tokio")):
        group = [r for r in rows if r["runtime"] == key]
        require(sorted(int(r["block"]) for r in group) == [1, 2, 3, 4, 5] and
                all(r["hops"] == "1000000" and r["exit"] == "0" and r["ok"] == "True" for r in group),
                f"wave: {key}")
        yield stage1.table_row(label, *(f"{median(int(r[k]) for r in group):,}"
                                      for k in ("spawn_ms", "wave_ms", "total_ms")))


def probe_rows(matched, report):
    require(matched["tools"]["wpo"] == report["tool"], "probe compiler mismatch")
    require(set(report["cases"]) == set(probes.CASES), "probe catalog")
    for name, case in report["cases"].items():
        builds = matched["cases"][name]["builds"]
        switch = "BENDER_WPO_" + probes.CASES[name][0]
        for key, arm, flags in (("probe", "wpo", {}), ("disabled", "before", {switch: "0"})):
            build = case[key]
            require(build["flags"] == flags and build["generated"] == builds[arm]["generated"]
                    and not build["permutation"], f"{name}: probe flags or code")
        counts = []
        for size in ("small", "performance"):
            result = case["results"][size]
            normal, forced = [probes.counts(name, s.encode()) for s in result["stderr"]]
            require(normal == result["commits"] > 0 and forced == result["forced"] == 0,
                    f"{name}: probe count")
            counts.extend([f"{normal:,}", forced])
        yield stage1.table_row(name, *counts)


def verify(report, before, after):
    require(report["status"] == "complete" and report["units"] == "ns", "incomplete run")
    if after == THIRD:
        require(report.get("full_parity") is True, "missing full parity")
        require(not any(key.endswith("_control") for key in report), "unexpected control")
    require(report["stdin"] == (game.PINS / "input.400000.fa.sha256").read_text().strip(), "stdin")
    for arm, revision in (("before", before), ("wpo", after)):
        tool = report["tools"][arm]
        require(tool["revision"] == revision and tool["version"].endswith(revision[:9]) and
                re.fullmatch("[a-f0-9]{64}", tool["driver"]), f"{arm}: driver")
    require(list(report["cases"]) == list(game.CASES), "catalog")
    rows, times = [], {}
    changed = ({"binary-trees", "nbody", "fannkuch"} if before == FIRST
               else {"k-nucleotide", "fannkuch"})
    for name, size in game.CASES.items():
        case = report["cases"][name]
        require(case["input"] == (size or "FASTA 400000") and case["sources"] == game.sources(name)
                and case["stdout"] == game.expected(name), f"{name}: input or output pin")
        for arm in ARMS:
            build = case["builds"][arm]
            require(build["flags"] == {} and re.fullmatch("[a-f0-9]{64}", build["binary"]),
                    f"{name}: production flags or binary")
            if arm != "c":
                fixed = arm == "before" and before == FIRST and name == "fannkuch"
                require(build["permutation"] is fixed and re.fullmatch("[a-f0-9]{64}", build["generated"]),
                        f"{name}: generated code")
                current = after == THIRD and arm == "wpo"
                fill = int(current and name == "fannkuch")
                hit = 2 if current and name == "k-nucleotide" else 0
                require(build["sites"] == {"entry": fill, "table": hit, "decode": 0},
                        f"{name}: unexpected sites")
                if after == THIRD:
                    require(build["fills"] == fill and build["reuse"] == 0,
                            f"{name}: unexpected writer or reuse")
        builds = case["builds"]
        require((builds["wpo"]["generated"] != builds["before"]["generated"]) == (name in changed),
                f"{name}: generated source difference")
        for block in case["blocks"]:
            for key in ("load_before", "load_after"):
                require(isfinite(block[key]) and block[key] >= 0, f"{name}: load")
        samples = [b["ns"] for b in case["blocks"]]
        med = summarize(samples, [ARMS, *permutations(ARMS)], name)
        require(case["median_ms"] == med, f"{name}: median")
        times[name] = med
        old, new, c = (med[a] for a in ARMS)
        wins = sum(row["wpo"] < row["before"] for row in samples[1:])
        rows.append(f"| {name} | {old:.3f} | {new:.3f} | {c:.3f} | {new/old-1:+.1%} | "
                    f"{wins}/6 | {new/c:.3f}× |")
    for arm in ARMS[:2]:
        ratio = geometric_mean(m[arm] / m["c"] for m in times.values())
        require(isclose(ratio, report["over_c"][arm], rel_tol=1e-12), "geometric mean")
    if before == FIRST:
        table = report["table_control"]
        require(table["flags"] == {"BENDER_WPO_TABLE_HIT": "1", "BENDER_WPO_TABLE_REUSE": "1"}
                and table["sites"]["table"] == 2, "table switches")
        rows += ["| fannkuch, permutation template | " + control(report, "permutation_control", "pattern"),
                 "| k-nucleotide, table hit and reuse | " + control(report, "table_control", "tables")]
    return rows


def current_rows(matched, panel, go, languages):
    # Compare generated C across separate sessions. Mach-O paths and linker
    # IDs can differ, so verify identical binaries only in the Go reuse run.
    # AI-authored by OpenAI GPT-6.3 Astra.
    require(go["go"] == "go version go1.27.5 darwin/arm64", "Go version")
    require(matched["tools"]["wpo"]["driver"] == panel["driver"] == languages["sha256"]["bender-native"],
            "different compiler")
    require(matched["host"] == panel["host"] == languages["platform"], "different host")
    require(matched["tools"]["wpo"]["version"] == panel["tools"]["wpo"] and
            matched["tools"]["c"] == panel["tools"]["c"], "different build tools")
    require(languages["tools"] == {
        "bender-native": panel["tools"]["wpo"], "c": panel["tools"]["c"],
        "rust": "rustc 1.100.1 (20ddd0171 2026-11-25) (Homebrew)", "sbcl-best": "SBCL 2.6.11",
        "chez": "10.4.1", "bun": "1.4.3", "luajit": "LuaJIT 2.1.1795877850",
    }, "seven-runtime toolchains")
    for name, case in matched["cases"].items():
        require(case["builds"]["wpo"]["generated"] == panel["cases"][name]["generated"],
                f"{name}: different production C")
        if name in stage1.FIVE:
            require(case["builds"]["wpo"]["generated"] == languages["cases"][name]["native_c"],
                    f"{name}: different AOT C")
    return stage1.paired_rows(panel, go, THIRD) + stage1.language_rows(languages, THIRD, SWITCHES)


def check_current(rows, panel, go):
    text = (game.ROOT / "docs/benchmarks.md").read_text(encoding="utf-8")
    page = text.splitlines()
    for row in rows:
        require(page.count(row) == 1, "missing or duplicated row: " + row)
    readme = (game.ROOT / "README.md").read_text(encoding="utf-8")
    for label, value in [("C", panel["wpo_over"]["c"]), ("Go", go["wpo_over_go"])]:
        phrase = f"{value:.3f}× {label}"
        require(phrase in text and phrase in readme, "missing ratio: " + phrase)
    for ratio, peer in zip(next(r for r in rows if r.startswith("| Bender / peer")).split(" | ")[2:],
                           ("C", "Rust", "SBCL-best", "Chez Scheme", "Bun", "LuaJIT"), strict=True):
        require(f"{ratio.rstrip(' |')} {peer}" in readme, "README ratio: " + peer)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--export-languages", type=Path, metavar="RUN")
    parser.add_argument("--output", type=Path, help="new JSON path for --export-languages")
    args = parser.parse_args()
    if args.export_languages:
        if not args.output or args.output.exists() or args.check:
            parser.error("--export-languages requires an unused --output path and no --check")
        stage1.export_languages(args.export_languages, args.output, THIRD, SWITCHES)
        return
    rows = []
    previous = None
    for before, after in [(FIRST, SECOND), (SECOND, THIRD)]:
        data = json.loads((DATA / f"wpo-revisions-{after[:9]}.json").read_text(encoding="utf-8"))
        rows.extend(verify(data, before, after))
        rows.extend(aggregates(data))
        if previous:
            require(previous["tools"]["wpo"] == data["tools"]["before"], "baseline driver changed")
            for name, case in data["cases"].items():
                require(previous["cases"][name]["builds"]["wpo"]["generated"] ==
                        case["builds"]["before"]["generated"], f"{name}: baseline source changed")
        previous = data
    rows.extend(wave_rows())
    rows.extend(probe_rows(data, stage1.load(CURRENT, "probes")))
    panel, go, languages = (stage1.load(CURRENT, key) for key in ("paired", "go", "languages"))
    peers = current_rows(data, panel, go, languages)
    if args.check:
        guide = (game.ROOT / "docs/benchmark-performance.md").read_text(encoding="utf-8").splitlines()
        for row in rows:
            require(guide.count(row) == 1, f"missing or duplicated row: {row}")
        check_current(peers, panel, go)
        print(f"Verified {len(rows)} diagnostic rows, {len(peers)} peer rows at {THIRD[:9]}")
    else:
        print("\n".join(rows + peers))


if __name__ == "__main__":
    main()
