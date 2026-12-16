"""AI-authored reduction of the 4863bde4a language-panel receipts. Run without -O."""
from collections import defaultdict
import csv
import json
from pathlib import Path
import re
from statistics import geometric_mean, median
import sys

HERE = Path(__file__).resolve().parent
BENCH = HERE.parents[1]
sys.path.insert(0, str(BENCH / "benchmarksgame"))
sys.path.insert(0, str(BENCH))
import game_work_policy as policy
from panel_scope import extended_panel

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(exist_ok=True, parents=True)


def load(name):
    return json.loads((root / (name + ".json")).read_text())


times = defaultdict(lambda: defaultdict(dict))


def add(suite, row, arm, values):
    values = list(values)
    if len(values) != 5 or min(values) <= 0 or arm in times[suite][row]:
        raise ValueError((suite, row, arm, values))
    times[suite][row][arm] = values


micro = load("micro/results")["suites"]
eight = micro["eight-row"]
native = "bender-aot-native"
for arm, runs in eight["samples"].items():
    assert all(r["rc"] == 0 for r in runs)
    for row in eight["analysis"]["median_ms"][arm]:
        add("Micro", row, arm, (r["rows"][row] for r in runs))
    if arm.startswith("bender-"):
        add("Loop", "matrix_statistics_loops", arm, (r["rows"]["matrix_statistics_loops"] for r in runs))
numba = load("numba")
for row in numba[0]:
    add("Micro", row, "numba", (r[row] for r in numba))

ext = load("extended/results")["suites"]["extended"]
for name, result in ext["results"].items():
    row, arm = name.split("/")
    if not result["warmup_ok"]:
        assert name == "spectral-norm/sbcl"
        continue
    assert all(r["ok"] and not r["rc"] for r in result["samples"])
    arm = {"haxe_hlc": "haxe", "haxe_hl": "haxe-jit", "js": "javascript"}.get(arm, arm)
    if name == "fannkuch-redux/sbcl":
        arm = "sbcl-4-workers"
    add("Extended", row, arm, (r["ms"] for r in result["samples"]))
for name, values in load("repairs").items():
    add("Extended", *name.split("/"), values)
for name, values in load("variants").items():
    add("Variants", *name.split("/"), values)

games = load("game-busy/results")
small = load("game-small/results")
assert games.keys() == small.keys() == policy.PERF.keys()
for row, result in games.items():
    assert all(r["status"] == 0 and r["stdout_sha256"] == small[row]["oracle_sha256"]
               for r in small[row]["runs"])
    assert {r["arm"] for r in small[row]["runs"]} == {r["arm"] for r in result["runs"]}
    samples = defaultdict(list)
    for r in result["runs"]:
        assert r["status"] == 0 and r["stdout_sha256"] == result["oracle_sha256"]
        if r["pair"] >= 0 and r["attempt"] == 0:
            if r["arm"] != "julia-warm":
                samples[r["arm"]].append(r["elapsed_ns"] / 1e6)
            if r["kernel_s"] is not None:
                samples[r["arm"] + "-kernel"].append(r["kernel_s"] * 1000)
    for arm, values in samples.items():
        add("Kernel" if arm.endswith("-kernel") else "Game", row, arm, values)
for name, values in load("game-extra").items():
    add("Game", *name.split("/"), values)
for key, samples in load("wave").items():
    if not key.startswith("1000000/"):
        continue
    assert all(r["ok"] and r["result"] == 1000000 for r in samples)
    arm = key.split("/")[1].replace("janet-", "bender-")
    for metric in ("spawn_ms", "wave_ms", "total_ms"):
        add("Million", metric, arm, (r[metric] for r in samples))
for arm, items in load("startup").items():
    if not isinstance(items, list):
        continue
    for metric in ("wall", "kernel"):
        add("P1", metric, arm, (float(re.search(metric + r"_s=(\S+)", r)[1]) * 1000
                                for r in items if r.startswith("sample ")))
runtime = load("runtime")
for name, items in runtime.items():
    if not any("error" in r for r in items):
        add("Diagnostics", name, "wall", (r["ms"] for r in items))
local = load("local")
local["concurrency-vm"] = [r["stdout"].splitlines() for r in runtime["concurrency"]]
checks = {}
for arm, items in local.items():
    for lines in zip(*items, strict=True):
        key, count, _, _, _, checksum = lines[0].split()
        assert all(line.split()[-1] == checks.setdefault(key, checksum) for line in lines)
        factor = 2 if key in ("chan-buffered", "chan-try", "fiber-spawn", "thread-buffered") else 1
        add("Internal", key, arm, (float(line.split()[3]) * int(count) * factor / 1e6 for line in lines))

with (out / "milliseconds.csv").open("w", newline="") as file:
    w = csv.writer(file, lineterminator="\n")
    w.writerow(["suite", "benchmark", "configuration", "median_ms", "min_ms", "max_ms",
                *[f"sample_{i}_ms" for i in range(1, 6)]])
    for suite, rows in times.items():
        for row, cols in rows.items():
            for arm, v in cols.items():
                w.writerow([suite, row, arm, *(f"{x:.9f}" for x in (median(v), min(v), max(v), *v))])

lines = ["# All measurements in milliseconds", "",
         "AI-generated from five original samples per cell. [Interpretation and limits](README.md). "
         "Ratios are Bender time / comparator time. A positive Δ means extra Bender time. "
         "Each sum covers one median per shared row. Row ratios get equal weight in the geometric mean.", ""]


def table(headers, data):
    lines.extend(["| " + " | ".join(headers) + " |", "|---|" + "---:|" * (len(headers) - 1)])
    lines.extend("| " + " | ".join(row) + " |" for row in data)
    lines.append("")


def ms(x):
    return f"{x:.5f}" if abs(x) < 1 else f"{x:.3f}"


extended = extended_panel(BENCH.parent)["rows"]
logical = policy.report()["rows"]
for suite, b in [("Micro", native), ("Extended", native), ("Game", "bender-native")]:
    lines.extend([f"## {suite} gaps", ""])
    rows = times[suite]
    data = []
    for arm in sorted({c for r in rows.values() for c in r if c != b}):
        pairs = {name: (median(r[b]), median(r[arm])) for name, r in rows.items() if arm in r}
        groups = [(arm, pairs)]
        if suite == "Extended" and arm in ("julia", "c", "rust", "sbcl"):
            groups.append((arm + " · matched", {k: v for k, v in pairs.items()
                           if extended[k]["comparators"][arm]["classification"] == "matched-work"}))
            if arm == "julia":
                groups.append(("julia · no coro", {k: v for k, v in pairs.items() if k != "coro-prime-sieve"}))
        if suite == "Game" and arm in ("julia", "c", "rust", "sbcl", "sbcl-best"):
            groups.append((arm + " · logical", {k: v for k, v in pairs.items()
                           if logical[k]["comparators"][arm]["classification"] == "logical-work"}))
        for label, cells in groups:
            a, z = zip(*cells.values())
            ratio = geometric_mean(x / y for x, y in cells.values())
            data.append([label, str(len(cells)), ms(sum(a)), ms(sum(z)), ms(sum(a) - sum(z)),
                         f"{ratio:.3f}×", str(sum(x < y for x, y in cells.values()))])
    table(["Comparator", "Rows", "Bender ms", "Other ms", "Δ ms", "Ratio", "Bender lower"], data)
    table(["Workload", "Bender", "Julia", "Julia min", "Δ Julia", "C", "Δ C", "Rust", "Δ Rust", "SBCL"],
          [[k, ms(median(r[b])), ms(median(r["julia"])), ms(min(r["julia"])), ms(median(r[b])-median(r["julia"])),
            ms(median(r["c"])), ms(median(r[b])-median(r["c"])), ms(median(r["rust"])),
            ms(median(r[b])-median(r["rust"])), ms(median(r["sbcl"])) if "sbcl" in r else "—"]
           for k, r in rows.items()])

for suite, rows in times.items():
    lines.extend([f"## {suite} medians", ""])
    arms = sorted({arm for cols in rows.values() for arm in cols})
    width = 8 if suite == "Million" else 7
    for start in range(0, len(arms), width):
        group = arms[start:start + width]
        table(["Workload", *group], [[name, *(ms(median(cols[a])) if a in cols else "—" for a in group)]
                                      for name, cols in rows.items()])
lines.extend(["## Apple matrix companion", "", "1000×1000; first call separate from seven repetitions.", ""])
table(["Backend", "Boundary", "First ms", "Median ms"],
      [[r["backend"], r["boundary"], r["first_ms"], r["median_ms"]]
       for a in micro["apple-matrix"]["arms"].values() for r in a.get("rows", [])])
lines.extend(["## Pi driver", "", "Median of six block medians. Separate from the stock ports.", ""])
pi = load("pi/panel")["blocks"]
table(["Arm", "Median ms"], [[a, ms(median(median(b[a]["ms"]) for b in pi))] for a in pi[0]])
lines.extend(["## Record microbenchmarks", "", (root / "records/results.md").read_text().rstrip(), ""])
lines.extend(["## Smaller chain sizes", "", "One observation per cell; total phase ms.", ""])
small = defaultdict(dict)
for key, samples in load("wave").items():
    n, arm = key.split("/")
    if n != "1000000":
        assert samples[0]["ok"]
        small[n][arm.replace("janet-", "bender-")] = ms(samples[0]["total_ms"])
arms = list(small["10000"])
table(["Hops", *arms], [[n, *(v[a] for a in arms)] for n, v in small.items()])
(out / "tables.md").write_text("\n".join(lines))
