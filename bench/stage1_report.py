"""Recompute the published Stage 1 tables from the retained measurements.

The three process panels use different schedules. Keep the denominators and
warm-up rules local to each panel. AI-authored by OpenAI GPT-6.3 Astra.
"""
from argparse import ArgumentParser
from collections import Counter
from hashlib import sha256
from itertools import permutations
import json
from math import isclose, isfinite
from pathlib import Path
import re
from statistics import geometric_mean, median

import wpo_game_progress as game
from wpo_game_progress import require


HERE = Path(__file__).resolve().parent
REV = "688345da3d96a766d8da785e6621cdeee978c6bb"
DATA = HERE / "results" / f"stage1-{REV[:9]}"
FIVE = ("mandelbrot", "spectralnorm", "fannkuch", "binary-trees", "nbody")
PEERS = ("bender-native", "c", "rust", "sbcl-best", "chez", "bun", "luajit")
FLAGS = "TVEC_BOUNDS NEST DIRECT STATE UNBOXED RECURSIVE SCALAR SPEC GUARDED_CALLS CALL_ABI".split()
LISP = ("source", "aot", "wpo", "default", "declared")


def load(folder, name):
    return json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))


def export_analysis(root, output):
    """Condense two verified, untimed diagnostic runs; leave host paths out."""
    coverage = load(root / "base", "semantic-coverage")
    edge = load(root / "edges", "results")
    require(coverage["bender-version"].endswith(REV[:9]) and edge["revision"] == REV, "revision")
    require(edge["verify_only"] and edge["status"] == "complete" and
            edge["arm64_edges"]["status"] == "active", "ARM64 evidence")
    summary = dict(revision=REV, compiler=coverage["bender-sha256"], settings=coverage["settings"],
                   applications={}, edges={})
    for name, result in coverage["applications"].items():
        entry = result["entry"]
        storage = entry["analysis"]["storage"]
        summary["applications"][name] = dict(
            source=entry["source"], sha256=result["source-sha256"],
            verified=sum(f["capture"] == "verified" for f in entry["definitions"]),
            compiler_refused=entry["compiler-refusals"], verifier_refused=entry["verifier-refusals"],
            rows=entry["verified-ssa-rows"], storage=storage["ssa-row-storage"],
            dispatch=Counter(e["kind"] for e in storage["dispatch"]),
            machine_frames=len(result["machine-emission"]["frames"]))
    for arm in edge["arms"]:
        build = edge["builds"][arm]
        result = dict(leaf=build["plan"]["arm64_leaf"],
                      linked=build["linked_arm64"]["mandel-iter"]["leaf_sha256"], inputs={})
        for n, item in edge["inputs"].items():
            probes = item["probes"][arm]
            require(all(s["stdout_sha256"] == item["oracle"]["sha256"] for s in probes.values()), n)
            result["inputs"][n] = dict(stdout=item["checks"][arm],
                                       hits={k: s["mandel_iter_machine_hits"] for k, s in probes.items()})
        summary["edges"][arm] = result
    output.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")


def check_analysis(report):
    apps = list(report["applications"].values())
    require(report["revision"] == REV and len(apps) == 14, "coverage inputs")
    for app in apps:
        require(game.digest(game.ROOT / app["source"]) == app["sha256"], app["source"])
    require(sum(a["verified"] for a in apps) == 86 and sum(a["rows"] for a in apps) == 6422,
            "verified definitions")
    require(sum((Counter(a["compiler_refused"]) for a in apps), Counter()) ==
            {"mutable-capture": 2} and not any(a["verifier_refused"] for a in apps), "refusals")
    require(sum(a["storage"]["boxed"] for a in apps) == 6421 and
            sum(a["machine_frames"] for a in apps) == 0, "storage")
    require(sum((Counter(a["dispatch"]) for a in apps), Counter()) ==
            {"generic": 602, "boxed-target": 68}, "dispatch")
    for state, instructions, stack in [("off", 146, 16), ("on", 137, 0)]:
        arm = report["edges"][f"captures-arm64-edges-{state}"]
        leaf = arm["leaf"]
        require(leaf["instruction_count"] == instructions and leaf["frame_bytes"] == stack and
                leaf["stack_loads"] == leaf["stack_stores"] == stack // 8 and
                leaf["arithmetic_guards"] == 2, "ARM64 code")
        for n in (200, 1600):
            item = arm["inputs"][str(n)]
            pin = (game.expected("mandelbrot") if n == 1600 else
                   game.digest(game.GAME / "expected/mandelbrot.200.out"))
            require(item["stdout"] == pin and
                    item["hits"] == {"normal": n*n, "forced": 0, "helper-enabled": 0}, "ARM64 hits")


def export_languages(root, output):
    """Keep every time and load flag, dropping local filenames and process lists."""
    m = load(root, "manifest")
    require(m["programs"] == list(FIVE) and m["arms"] == list(PEERS), "language panel")
    require(m["git_head"] == REV and m["measurement"]["size"] == "perf" and
            m["measurement"]["pairs"] == 5 and m["measurement"]["warmups"] == 1, "language inputs")
    builds = load(root, "builds")
    tools = {k: v["version"].splitlines()[0] for k, v in m["toolchains"].items()}
    # LuaJIT prints usage for --version; Homebrew puts its version in the executable name.
    if tools["luajit"].startswith("usage:"):
        version = re.fullmatch(r"luajit-(\d+\.\d+\.\d+)", Path(m["toolchains"]["luajit"]["path"]).name)
        require(version, "unknown LuaJIT version")
        tools["luajit"] = "LuaJIT " + version[1]
    report = dict(revision=REV, platform=m["platform"], arms=m["arms"], flags=FLAGS,
                  tools=tools, sha256={k: v["sha256"] for k, v in m["toolchains"].items()}, cases={})
    for name, case in load(root, "results").items():
        image = builds[name]["native"]
        flags = {k.removeprefix("BENDER_WPO_"): v for k, v in image["environment"].items()
                 if k.startswith("BENDER_WPO_")}
        require(flags == dict.fromkeys(FLAGS, "1"), f"{name}: flags")
        require(image["status"] == 0 and image["argv"][1] == "--aot" and
                image["argv"][3:-1] == ["--native", "--no-auto-pgo", "-o"], f"{name}: native build")
        require(not case["skips"] and case["oracle_sha256"] == game.expected(name), name)
        remaining = {}
        actual_order = {}
        for r in case["runs"]:
            key = (r["pair"], r["attempt"], r["arm"])
            require(r["status"] == 0 and r["stdout_sha256"] == game.expected(name), str(key))
            require(key not in remaining, "duplicate run")
            remaining[key] = r["elapsed_ns"]
            actual_order.setdefault(key[:2], []).append(r["arm"])
        attempts = []
        for row in case["pair_attempts"]:
            item = {k: row[k] for k in ("pair", "attempt", "flagged", "before", "after")}
            item["ns"] = {a: remaining.pop((row["pair"], row["attempt"], a))
                          for a in actual_order[row["pair"], row["attempt"]]}
            attempts.append(item)
        require(not remaining, "unexpected runs")
        report["cases"][name] = dict(stdout=case["oracle_sha256"], attempts=attempts,
                                     native_c=image["native_sha256"])
    language_rows(report)
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def table_row(label, *values):
    cells = [f"{x:.3f}" if isinstance(x, float) else str(x) for x in values]
    return "| " + " | ".join([label, *cells]) + " |"


def timings(blocks, arms, count):
    require(len(blocks) == count, "wrong sample count")
    for t in blocks:
        require(set(t) == set(arms) and all(isfinite(x) and x > 0 for x in t.values()),
                "missing or invalid sample")
    return {a: median(t[a] for t in blocks) for a in arms}


def ruby_digest(name):
    """The compiler inputs differ from the tracked Ruby on three string assignments."""
    source = (game.GAME / f"ports/ruby/{name}.rb").read_bytes()
    if name in ("fasta", "k-nucleotide", "revcomp"):
        key = b'line = ""' if name == "fasta" else b'bases = ""'
        source = source.replace(key, key.replace(b'""', b"String.new"))
    return sha256(source).hexdigest()


def paired_rows(panel, go):
    require(panel["status"] == "complete" and panel["full_parity"], "incomplete WPO panel")
    require(panel["revision"] == go["revision"] == REV and panel["host"] == go["host"], "host or build")
    require(panel["stdin"] == (game.PINS / "input.400000.fa.sha256").read_text().strip(), "FASTA input")
    require(go["gomaxprocs"] == 1 and panel["units"] == go["units"] == "ns", "Go policy or units")
    require(set(panel["cases"]) == set(game.CASES) and set(go["cases"]) == set(FIVE), "cases")
    rows = []
    for report, arms in [(panel, ("wpo", "c", "spinel")), (go, ("wpo", "go"))]:
        ratios = {arm: [] for arm in arms[1:]}
        loads = []
        for name, case in report["cases"].items():
            require(case["input"] == (game.CASES[name] or "FASTA 400000"), name)
            require(case["stdout"] == game.expected(name), f"{name}: output pin")
            require(case["binaries"]["wpo"] == panel["cases"][name]["binaries"]["wpo"], name)
            if report is go:
                require(case["go_source"] == game.digest(game.GAME / f"ports/go/{name}.go"), name)
            else:
                for key, digest in game.sources(name).items():
                    require(case["sources"][key] == digest, key)
                require(case["sources"][name + ".rb"] ==
                        game.digest(game.GAME / f"ports/ruby/{name}.rb"), name)
                require(ruby_digest(name) == case["ruby_compiled"], f"{name}: Ruby input")
            times = [block["ns"] for block in case["blocks"]]
            order = list(permutations(arms)) * (3 if report is go else 1)
            require([tuple(t) for t in times] == [arms, *order], f"{name}: order")
            loads.extend(b[k] for b in case["blocks"][1:] for k in ("load_before", "load_after"))
            ms = timings(times[1:], arms, 6)
            for a in arms:
                ms[a] /= 1e6
                require(isclose(ms[a], case["median_ms"][a]), f"{name}: {a} median")
            for a in ratios:
                ratios[a].append(ms["wpo"] / ms[a])
            rows.append(table_row(name, case["input"], *ms.values(),
                                  *(f"{r[-1]:.3f}×" for r in ratios.values())))
        for a, values in ratios.items():
            expected = report["wpo_over_go"] if report is go else report["wpo_over"][a]
            require(isclose(geometric_mean(values), expected), a)
            print(f"WPO/{a}: {expected:.3f}×, load {min(loads):.2f}–{max(loads):.2f}")
    experiment = panel["permutation_control"]
    arms = ("wpo", "pattern")
    require([tuple(b) for b in experiment["ns"]] == [arms, *([arms, arms[::-1]] * 3)],
            "permutation schedule")
    control = timings(experiment["ns"][1:], arms, 6)
    for a in arms:
        require(isclose(control[a] / 1e6, experiment["median_ms"][a]), a)
    rows.append(table_row("fannkuch", 10, *(x / 1e6 for x in control.values()),
                          f"{control['pattern'] / control['wpo']:.3f}×"))
    return rows


def language_rows(report):
    require(report["revision"] == REV and report["arms"] == list(PEERS)
            and report["flags"] == FLAGS and set(report["cases"]) == set(FIVE), "language panel")
    rows, attempts = [], []
    ratios = {a: [] for a in PEERS[1:]}
    for name in FIVE:
        case = report["cases"][name]
        require(case["stdout"] == game.expected(name), name)
        by_pair = {(a["pair"], a["attempt"]): a for a in case["attempts"]}
        wanted = [(i, n) for i in range(-1, 5) for n in range(1 + int(by_pair[i, 0]["flagged"]))]
        require(list(by_pair) == wanted and len(wanted) == len(case["attempts"]), name)
        for (pair, _), attempt in by_pair.items():
            i = pair % len(PEERS)
            require(tuple(attempt["ns"]) == PEERS[i:] + PEERS[:i], f"{name}: order")
        timings([a["ns"] for a in by_pair.values()], PEERS, len(wanted))
        attempts.extend(a for a in by_pair.values() if a["pair"] >= 0)
        raw = [by_pair[i, 0]["ns"] for i in range(5)]
        medians = timings(raw, PEERS, 5)
        for a in ratios:
            ratios[a].append(median(t["bender-native"] / t[a] for t in raw))
        rows.append(table_row(name, *(x / 1e6 for x in medians.values())))
    print(f"Load flags (including retries, excluding warm-ups): "
          f"{sum(a['flagged'] for a in attempts)}/{len(attempts)}")
    rows.append(table_row("Bender / peer", "1.000×",
                          *(f"{geometric_mean(v):.3f}×" for v in ratios.values())))
    return rows


def lisp_rows(data, count):
    require(data["bender"].endswith(REV[:9]) and not data.get("smoke"), "Lisp build")
    require(len(data["median_ms"]) == count and len(data["blocks"]) == 10, "Lisp coverage")
    for position in range(len(LISP)):
        require(Counter(b["order"][position] for b in data["blocks"]) == dict.fromkeys(LISP, 2),
                "unbalanced Lisp schedule")
    for block in data["blocks"]:
        require(block["order"] == list(block["ms"]), "Lisp order")
    require(data["sbcl"] == "SBCL 2.6.11", "SBCL version")
    rows = []
    for name, summary in data["median_ms"].items():
        raw = [{arm: v[name] for arm, v in block["ms"].items()} for block in data["blocks"]]
        ms = timings(raw, LISP, 10)
        require(all(isclose(ms[k], summary[k]) for k in LISP), name)
        rows.append(table_row(name, *ms.values(), sum(t["wpo"] < t["declared"] for t in raw)))
    return rows


def spec_rows(data):
    require(data["bender"].endswith(REV[:9]) and data["seed"] == 12345, "tester settings")
    rows = []
    modes = data["modes"]
    names = list(modes["vm"]["metrics"])
    require(len(names) == 10, "tester coverage")
    medians, peaks = [], []
    for mode in ("vm", "aot", "wpo"):
        samples = modes[mode]["samples"]
        seconds = timings([s["seconds"] for s in samples], names, 3)
        require(all(isclose(seconds[k], modes[mode]["metrics"][k]["median_seconds"])
                    for k in names), mode)
        medians.append(seconds)
        peaks.append(max(s["peak_rss_bytes"] for s in samples) / 1048576)
    for k in names:
        rows.append(table_row(k, *(m[k] * 1000 for m in medians)))
    rows.append(table_row("Peak RSS (MiB)", *peaks))
    return rows


def runtime_rows(data):
    require(data["version"].endswith(REV[:9]), "runtime build")
    rows = []
    for k in ("vm", "aot", "wpo", "bun", "deno", "node"):
        values = []
        for task, size in (("start", 20), ("install", 5), ("sql", 7), ("cpu", 3)):
            series = data[task][k]
            require(len(series) == size and all(isfinite(v) and v > 0 for v in series), task)
            values.append(median(series))
        rows.append(table_row(k, *values))
    require(set(data["http"]) == {"vm", "aot", "wpo", "bun", "deno", "node", "node-tcp"},
            "server coverage")
    for k, values in data["http"].items():
        require(len(values) == 3 and all(isfinite(v) and v > 0 for v in values), k)
        rows.append(table_row(k, *(round(f(values)) for f in (median, min, max))))
    return rows


def verify_sessions(data):
    """Both pairs of runs must come from the same driver and the indicated Spinel build."""
    panel, go = load(data, "paired"), load(data, "go")
    old, old_go = load(data, "paired-october"), load(data, "go-october")
    analysis, languages = load(data, "analysis"), load(data, "languages")
    application = load(data, "spec-lisp-panel")
    require("c8adb1c6" in panel["tools"]["spinel"] and "50efd5577" in old["tools"]["spinel"],
            "Spinel builds")
    require(go["go"] == old_go["go"] == "go version go1.27.5 darwin/arm64", "Go versions")
    require(panel["driver"] == old["driver"] == analysis["compiler"] ==
            languages["sha256"]["bender-native"] == application["sha256"]["bender"], "driver mismatch")
    for name, case in panel["cases"].items():
        require(case["generated"] == old["cases"][name]["generated"], f"{name}: generated C changed")
    check_analysis(analysis)
    print("First session (Spinel 50efd5577)")
    paired_rows(old, old_go)
    print("Published session (Spinel c8adb1c6)")
    return (paired_rows(panel, go) + language_rows(languages)
            + lisp_rows(load(data, "spec-lisp-loops"), 3)
            + lisp_rows(application, 8)
            + spec_rows(load(data, "spec-tester"))
            + runtime_rows(load(data, "runtime")))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, default=DATA)
    parser.add_argument("--export-languages", type=Path, metavar="RUN")
    parser.add_argument("--export-analysis", type=Path, metavar="RUN")
    parser.add_argument("--check", action="store_true", help="compare every row with the guide")
    args = parser.parse_args()
    if args.export_languages:
        export_languages(args.export_languages, args.data / "languages.json")
        return
    if args.export_analysis:
        export_analysis(args.export_analysis, args.data / "analysis.json")
        check_analysis(load(args.data, "analysis"))
        return
    rows = verify_sessions(args.data)
    if args.check:
        text = (game.ROOT / "docs/benchmarks.md").read_text(encoding="utf-8")
        page = text.splitlines()
        for row in rows:
            require(page.count(row) == 1, "missing or duplicated row: " + row)
        readme = (game.ROOT / "README.md").read_text(encoding="utf-8")
        for suffix in ("", "-october"):
            ratios = load(args.data, "paired" + suffix)["wpo_over"]
            for label, value in [("C", ratios["c"]), ("Spinel", ratios["spinel"]),
                                 ("Go", load(args.data, "go" + suffix)["wpo_over_go"])]:
                phrase = f"{value:.3f}× {label}"
                require(phrase in text and (suffix or phrase in readme), "missing ratio: " + phrase)
        for ratio, peer in zip(next(r for r in rows if r.startswith("| Bender / peer")).split(" | ")[2:],
                               ("C", "Rust", "SBCL-best", "Chez Scheme", "Bun", "LuaJIT"), strict=True):
            require(f"{ratio.rstrip(' |')} {peer}" in readme, "README ratio: " + peer)
        print(f"Verified {len(rows)} rows at {REV[:9]}")
    else:
        print("\n".join(rows))


if __name__ == "__main__":
    main()
