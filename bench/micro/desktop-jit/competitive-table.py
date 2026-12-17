"""AI-authored reduction of fresh CPU and accelerator panel receipts to milliseconds."""
import argparse
import csv
import json
from pathlib import Path
from statistics import median
import sys

BENCH = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(BENCH), str(BENCH / "benchmarksgame")]
from panel_scope import EXTENDED, GAME, MICRO, extended_panel
import game_work_policy

LOOP = "bender-loop-jit"
OFF = "bender-jit"
PEERS = ("julia", "c", "rust", "sbcl")


def measures(panel, game):
    suites = {"Warm micros": {}, "Extended": {}, "Benchmarks Game": {}}
    issues = []
    blocks = panel["blocks"]
    micro = panel["suites"]["eight-row"]
    for bench in MICRO + ("matrix_statistics_loops",):
        row = suites["Warm micros"][bench] = {}
        for arm, runs in micro["samples"].items():
            if bench == "matrix_statistics_loops" and not arm.startswith("bender-"):
                continue
            values = [r["rows"].get(bench, 0) for r in runs if r["rc"] == 0]
            if len(values) == blocks and all(x > 0 for x in values):
                row[arm] = values
            elif bench != "matrix_statistics_loops":
                issues.append(f"Warm micros / {bench} / {arm}: incomplete or below timer resolution")

    ext = panel["suites"]["extended"]
    for key, rec in ext["results"].items():
        bench, arm = key.split("/")
        row = suites["Extended"].setdefault(bench, {})
        values = [r["ms"] for r in rec["samples"] if r["rc"] == 0 and r["ok"]]
        if rec["warmup_ok"] and len(values) == blocks and all(x > 0 for x in values):
            row[arm] = values
        else:
            issues.append(f"Extended / {key}: incomplete or output refused")
    issues.extend(f"Extended / {key}: {status}" for key, status in ext["status"].items()
                  if "/" in key and key not in ext["results"] and status != "verified")

    for bench, rec in game.items():
        row = suites["Benchmarks Game"][bench] = {}
        for r in rec["runs"]:
            if r["pair"] < 0 or r["attempt"] != 0:
                continue
            if r["status"] != 0 or r["stdout_sha256"] != rec["oracle_sha256"]:
                raise ValueError(f"Game output or exit failed: {bench}/{r['arm']}")
            row.setdefault(r["arm"], []).append(r["elapsed_ns"] / 1e6)
        for arm, why in rec["skips"].items():
            issues.append(f"Benchmarks Game / {bench}/{arm}: {why}")
    return suites, issues


def table(headers, rows):
    return ["| " + " | ".join(headers) + " |",
            "|---|" + "---:|" * (len(headers) - 1),
            *("| " + " | ".join(map(str, row)) + " |" for row in rows), ""]


def ms(n):
    return f"{n:,.4f}" if abs(n) < 1 else f"{n:,.3f}"


def gap(n):
    return ("+" if n >= 0 else "−") + ms(abs(n))


def benchmark_table(rows, aot, arms):
    def at(cell, arm):
        return ms(median(cell[arm])) if arm in cell else "—"

    def peer(cell, arm):
        if LOOP not in cell or arm not in cell:
            return at(cell, arm)
        return f"{at(cell, arm)} ({gap(median(cell[LOOP]) - median(cell[arm]))})"

    return table(["Program", "Bender loop JIT", "Bender loop off", "Bender native AOT", *arms],
                 ([bench, at(cell, LOOP), at(cell, OFF), at(cell, aot),
                   *(peer(cell, arm) for arm in arms)] for bench, cell in rows.items()))


def subtotals(suites):
    ext = extended_panel(BENCH.parent)["rows"]
    game = game_work_policy.report()["rows"]
    data = []
    for suite, rows in suites.items():
        for arm in PEERS:
            peer = "sbcl-best" if suite == "Benchmarks Game" and arm == "sbcl" else arm
            pairs = {name: (median(cell[LOOP]), median(cell[peer])) for name, cell in rows.items()
                     if LOOP in cell and peer in cell}
            if suite == "Extended":
                pairs = {n: v for n, v in pairs.items() if ext[n]["comparators"][arm]["classification"] == "matched-work"}
            elif suite == "Benchmarks Game":
                pairs = {n: v for n, v in pairs.items() if game[n]["comparators"][peer]["classification"] == "logical-work"}
            if pairs:
                a, b = map(sum, zip(*pairs.values()))
                data.append([suite, peer, len(pairs), ms(a), ms(b), gap(a - b)])
    return table(["Suite", "Peer", "Rows", "Bender loop JIT ms", "Peer ms", "Gap ms"], data)


def matrix_section(matrix):
    arms = matrix["arms"]
    julia = arms.get("julia", {}).get("rows", [])
    ref = float(julia[0]["median_ms"]) if julia else None
    rows = []
    for arm, result in arms.items():
        if arm == "build-native" and result["status"] == "ok":
            continue
        if not result.get("rows"):
            rows.append([arm, result["status"].replace("|", "/").replace("\n", " "), "—", "—", "—", "—"])
        for row in result.get("rows", []):
            warm = float(row["median_ms"])
            rows.append([arm, row["boundary"], ms(float(row["first_ms"])), ms(warm),
                         gap(warm - ref) if ref is not None else "—", row["max_scaled_error"]])
    return [f"Same {matrix['n']}×{matrix['n']} Float32 operands; CPU arms use "
            f"{matrix['threads']} worker(s). Bender's Float64 fallback promotes those operands. "
            "Device-resident timing excludes upload and readback, while transfer-inclusive results include both. "
            "First call excludes process startup. This is separate from the stock Float64 matrix row.", "",
            *table(["Backend", "Boundary", "First ms", "Warm median ms",
                    "Δ vs Julia prebuilt f32 CPU, ms", "Max scaled error"], rows)]


def report(panel_dir, game_dir, out, extended_dir=None):
    panel = json.loads((panel_dir / "results.json").read_text())
    if extended_dir is not None:
        extended = json.loads((extended_dir / "results.json").read_text())
        if panel["blocks"] != extended["blocks"]:
            raise ValueError("micro and extended block counts differ")
        panel["suites"]["extended"] = extended["suites"]["extended"]
    game = json.loads((game_dir / "results.json").read_text())
    meta = json.loads((game_dir / "manifest.json").read_text())
    suites, issues = measures(panel, game)
    for (suite, rows), required in zip(suites.items(), (MICRO, EXTENDED, GAME), strict=True):
        missing = [name for name in required if LOOP not in rows.get(name, {})]
        if missing:
            raise ValueError(f"missing accepted loop JIT data in {suite}: {', '.join(missing)}")
    game_blocks = meta["measurement"]["pairs"]
    if any(len(values) != game_blocks for row in suites["Benchmarks Game"].values() for values in row.values()):
        raise ValueError("incomplete Game timing series")
    flagged = [item["flagged"] for r in game.values() for item in r["pair_attempts"]
               if item["pair"] >= 0 and item["attempt"] == 0]
    out.mkdir(parents=True, exist_ok=True)
    with (out / "milliseconds.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["suite", "program", "arm", "median_ms", "sample_ms"])
        for suite, rows in suites.items():
            for name, row in rows.items():
                for arm, samples in row.items():
                    writer.writerow([suite, name, arm, f"{median(samples):.9f}",
                                     ";".join(f"{x:.9f}" for x in samples)])
    lines = ["# CPU language gaps with Bender's loop JIT", "",
             f"AI-run measurement at `{meta['git_head'][:9]}`. Positive gaps mean Bender took more time. "
             "Fresh measurements are shown in milliseconds. The Bender source columns use the same build and "
             "automatic leaf JIT; the loop setting is the difference. Verified native AOT is a separate control.", "",
             f"{panel['blocks']} original blocks in the micro and extended suites; {game_blocks} in Game. "
             f"The Game sampler flagged {sum(flagged)}/{len(flagged)} timed original blocks. "
             "This is a local screen; CPU parity is not qualified on a quiet host.", "",
             "## Reviewed CPU totals", "",
             "Totals sum one median per shared program. Extended and Game totals use each peer's reviewed "
             "logical-work subset. The warm micro totals use the stock ports, including their known work differences.", "",
             *subtotals(suites)]
    for suite, rows in suites.items():
        aot = "bender-native" if suite == "Benchmarks Game" else "bender-aot-native"
        arms = ("julia", "c", "rust", "sbcl-best") if suite == "Benchmarks Game" else PEERS
        scope = "Warm time reported inside each process." if suite == "Warm micros" else "Whole process, including startup."
        lines += [f"## {suite}", "", scope + " Peer cells show `ms (Bender loop JIT minus peer, ms)`.", "",
                  *benchmark_table(rows, aot, arms)]
    lines += ["## Apple matrix hardware", "", *matrix_section(panel["suites"]["apple-matrix"])]
    if issues:
        lines += ["## Unavailable results", "", *("- " + x for x in issues), ""]
    (out / "README.md").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("panel", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--extended", type=Path, help="separate extended panel result directory")
    args = parser.parse_args()
    report(args.panel, args.game, args.out, args.extended)
