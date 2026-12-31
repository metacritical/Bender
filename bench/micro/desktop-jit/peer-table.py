"""AI-authored reduction of fresh CPU and accelerator panel receipts to milliseconds."""
import argparse
import csv
import json
from pathlib import Path
from statistics import median
import sys

BENCH = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(BENCH), str(BENCH / "benchmarksgame"), str(BENCH / "micro/panel")]
from panel_scope import EXTENDED, GAME, MICRO, extended_panel
import game_work_policy
import ruby_native

LOOP = "bender-loop-jit"
OFF = "bender-jit"
PEERS = ("julia", "c", "rust", "sbcl")


def measures(panel, game):
    suites = {"Warm micros": {}}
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
    issues.extend(f"Warm micros / {arm}: {panel['status'][arm]}" for arm in ruby_native.PEERS
                  if arm in panel.get("status", {}) and arm not in micro["samples"])

    if ext := panel["suites"].get("extended"):
        suites["Extended"] = {}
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

    if game:
        suites["Benchmarks Game"] = {}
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


def benchmark_table(rows, aot, arms, baseline=LOOP):
    def at(cell, arm):
        return ms(median(cell[arm])) if arm in cell else "—"

    def peer(cell, arm):
        if baseline not in cell or arm not in cell:
            return at(cell, arm)
        return f"{at(cell, arm)} ({gap(median(cell[baseline]) - median(cell[arm]))})"

    return table(["Program", "Bender loop JIT", "Bender loop off", "Bender native AOT", *arms],
                 ([bench, at(cell, LOOP), at(cell, OFF), at(cell, aot),
                   *(peer(cell, arm) for arm in arms)] for bench, cell in rows.items()))


def subtotals(suites):
    ext = extended_panel(BENCH.parent)["rows"]
    game = game_work_policy.report()["rows"]
    data = []
    for suite, rows in suites.items():
        aot = "bender-native" if suite == "Benchmarks Game" else "bender-aot-native"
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
                native = sum(median(rows[n][aot]) for n in pairs) if all(aot in rows[n] for n in pairs) else None
                data.append([suite, peer, len(pairs), ms(a), ms(b), gap(a - b),
                             ms(native) if native is not None else "—",
                             gap(native - b) if native is not None else "—"])
                if suite == "Warm micros" and "matrix_multiply" in pairs:
                    lhs, rhs = pairs["matrix_multiply"]
                    native_other = native - median(rows["matrix_multiply"][aot]) if native is not None else None
                    data.append(["Warm micros excluding matrix multiply", peer, len(pairs) - 1,
                                 ms(a - lhs), ms(b - rhs), gap((a - lhs) - (b - rhs)),
                                 ms(native_other) if native_other is not None else "—",
                                 gap(native_other - (b - rhs)) if native_other is not None else "—"])
    return table(["Suite", "Peer", "Rows", "Bender loop JIT ms", "Peer ms", "Loop JIT gap ms",
                  "Bender native AOT ms", "AOT gap ms"], data)


def matrix_section(matrix, retries):
    arms = dict(matrix["arms"])
    julia = arms.get("julia", {}).get("rows", [])
    julia_threads = matrix.get("julia_threads", matrix["threads"])
    if retries:
        if retries["inputs_sha256"] != matrix["inputs_sha256"]:
            raise ValueError("Julia matrix retry used different operands")
        if accepted := next((r for r in reversed(retries["attempts"]) if not r["rc"]), None):
            julia_threads = accepted["threads"]
            julia = accepted["rows"]
            if len(julia) != 1 or julia[0]["backend"] != "julia" or julia[0]["boundary"] != "prebuilt-f32" \
                    or int(julia[0]["n"]) != matrix["n"] or int(julia[0]["reps"]) != matrix["reps"]:
                raise ValueError("Julia matrix retry does not match the companion workload")
            arms[f"Julia retry ({julia_threads} worker(s))"] = {"status": "ok", "rows": julia}
    ref = float(julia[0]["median_ms"]) if julia else None
    rows = []
    for arm, result in arms.items():
        if arm == "build-native" and result["status"] == "ok":
            continue
        if not result.get("rows"):
            status = result["status"]
            if "timed out after" in status:
                status = "Timed out after " + status.split("timed out after ", 1)[1]
            rows.append([arm, status.replace("|", "/").replace("\n", " "), "—", "—", "—", "—"])
        for row in result.get("rows", []):
            warm = float(row["median_ms"])
            comparable = row["boundary"] in ("prebuilt-f32", "resident-f32", "upload-matmul-download-f32")
            rows.append([arm, row["boundary"], ms(float(row["first_ms"])), ms(warm),
                         gap(warm - ref) if ref is not None and comparable else "—", row["max_scaled_error"]])
    return [f"Same {matrix['n']}×{matrix['n']} Float32 operands; Bender CPU requests "
            f"{matrix['threads']} workers. The Julia CPU reference uses {julia_threads} "
            + ("worker" if julia_threads == 1 else "workers")
            + (" in a separate retry." if retries else ".") + " Bender's Float64 fallback promotes the operands. "
            "Device-resident timing excludes upload and readback, while transfer-inclusive results include both. "
            "First call excludes process startup. This is separate from the stock Float64 matrix row.", "",
            *table(["Backend", "Boundary", "First ms", "Warm median ms",
                    "Δ vs Julia prebuilt f32 CPU, ms", "Max scaled error"], rows)]


def report(panel_dir, out, game_dir=None, extended_dir=None, matrix_retries=None,
           ruby_native_dir=None, require_native_peer=False, game_aot_baseline=False):
    panel = json.loads((panel_dir / "results.json").read_text())
    if extended_dir is not None:
        extended = json.loads((extended_dir / "results.json").read_text())
        if panel["blocks"] != extended["blocks"]:
            raise ValueError("micro and extended block counts differ")
        panel["suites"]["extended"] = extended["suites"]["extended"]
    game = json.loads((game_dir / "results.json").read_text()) if game_dir else {}
    meta = json.loads((game_dir / "manifest.json").read_text()) if game_dir else None
    suites, issues = measures(panel, game)
    companion = (json.loads((ruby_native_dir / "results.json").read_text()) if ruby_native_dir else panel)
    native = companion["suites"].get(ruby_native.SUITE)
    if (native is not None or require_native_peer) and (
            native is None or not ruby_native.publishable(native, require_native_peer=require_native_peer)):
        peer = "Natalie or ClojureNative" if require_native_peer else "one comparison language"
        raise ValueError(f"Whole-process results require complete non-smoke timings for Bender and {peer}")
    expected = {"Warm micros": MICRO, "Extended": EXTENDED, "Benchmarks Game": GAME}
    game_baseline = "bender-native" if game_aot_baseline else LOOP
    for suite, rows in suites.items():
        required = expected[suite]
        baseline = game_baseline if suite == "Benchmarks Game" else LOOP
        missing = [name for name in required if baseline not in rows.get(name, {})]
        if missing:
            raise ValueError(f"missing accepted {baseline} data in {suite}: {', '.join(missing)}")
    game_note = ""
    if meta:
        game_blocks = meta["measurement"]["pairs"]
        if any(len(values) != game_blocks for row in suites["Benchmarks Game"].values() for values in row.values()):
            raise ValueError("incomplete Game timing series")
        flagged = [item["flagged"] for r in game.values() for item in r["pair_attempts"]
                   if item["pair"] >= 0 and item["attempt"] == 0]
        game_note = (f"Game uses {game_blocks} original blocks; its CPU sampler flagged "
                     f"{sum(flagged)}/{len(flagged)} timed blocks. ")
    out.mkdir(parents=True, exist_ok=True)
    with (out / "milliseconds.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["suite", "program", "arm", "median_ms", "sample_ms"])
        csv_suites = dict(suites)
        if native is not None:
            csv_suites["Startup, primes and Fibonacci"] = ruby_native.verified_samples(native)
        for suite, rows in csv_suites.items():
            for name, row in rows.items():
                for arm, samples in row.items():
                    writer.writerow([suite, name, arm, f"{median(samples):.9f}",
                                     ";".join(f"{x:.9f}" for x in samples)])
    version = panel["versions"][LOOP]
    panel_scope = "micro and extended panels" if "Extended" in suites else "warm micro panel"
    pending = ("This snapshot covers warm micros and the matrix companion; the larger CPU suites "
               "are separate measurements. " if len(suites) == 1 else "")
    lines = ["# CPU language gaps with Bender's loop JIT", "",
             f"AI-run measurement: {version}. Positive gaps mean Bender took more time. "
             "Fresh measurements are shown in milliseconds. The Bender source columns use the same build and "
             "automatic leaf JIT; the loop setting is the difference. Verified native AOT is a separate control.", "",
             f"{panel['blocks']} original blocks in the {panel_scope}. {pending}{game_note}"
             "This is a local screen; CPU parity is not qualified on a quiet host.", "",
             "## Reviewed CPU totals", "",
             "Totals sum one median per shared program. Extended and Game totals use each peer's reviewed "
             "logical-work subset. The warm micro totals use the stock ports, including their known work differences.", "",
             *subtotals(suites)]
    for suite, rows in suites.items():
        aot = "bender-native" if suite == "Benchmarks Game" else "bender-aot-native"
        arms = ("julia", "c", "rust", "sbcl-best") if suite == "Benchmarks Game" else PEERS
        native_arms = tuple(arm for arm in ruby_native.PEERS
                            if any(arm in row for row in rows.values()))
        scope = "Warm time reported inside each process." if suite == "Warm micros" else "Whole process, including startup."
        baseline = game_baseline if suite == "Benchmarks Game" else LOOP
        baseline_label = "Bender native AOT" if baseline == "bender-native" else "Bender loop JIT"
        lines += [f"## {suite}", "", scope + f" Peer cells show `ms ({baseline_label} minus peer, ms)`.", "",
                  *benchmark_table(rows, aot, arms + native_arms, baseline)]
        if native_arms:
            lines += ["Native peer ports appear as individual rows; the reviewed totals above use "
                      "the previously audited comparator arms.", ""]
    retries = json.loads(matrix_retries.read_text()) if matrix_retries else None
    lines += ["## Apple matrix hardware", "", *matrix_section(panel["suites"]["apple-matrix"], retries)]
    if native is not None:
        lines.extend(["", ruby_native.render(native).rstrip()])
    if issues:
        lines += ["## Unavailable results", "", *("- " + x for x in issues), ""]
    (out / "README.md").write_text("\n".join(lines).rstrip() + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("panel", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--game", type=Path, help="full Benchmarks Game result directory")
    parser.add_argument("--extended", type=Path, help="separate extended panel result directory")
    parser.add_argument("--matrix-retries", type=Path, help="separately recorded Julia matrix retries, with operand hash")
    parser.add_argument("--ruby-native", type=Path, help="startup, primes and Fibonacci result directory")
    parser.add_argument("--require-native-peer", action="store_true",
                        help="optionally require complete Natalie or ClojureNative coverage")
    parser.add_argument("--game-aot-baseline", action="store_true",
                        help="use Bender native AOT for Game differences in an AOT-only panel")
    args = parser.parse_args()
    try:
        report(args.panel, args.out, args.game, args.extended, args.matrix_retries,
               args.ruby_native, args.require_native_peer, args.game_aot_baseline)
    except ValueError as exc:
        parser.exit(1, f"{exc}\n")
