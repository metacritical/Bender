"""Check historical Bender and C measurements for the nine Game inputs.

Offline CSV validation AI-authored by OpenAI GPT-6.2 Sol Fast.
Session summaries and sample checks AI-authored by OpenAI GPT-6.2 Astra.
"""

import argparse
import csv
import math
from pathlib import Path
import re
from statistics import geometric_mean, median
from wpo_game_progress import ARMS, CASES, PINS, expected, orders, require


RESULTS = Path(__file__).resolve().parent / "results"
CAPTURE = RESULTS / "wpo-game-8062a53f6.csv"
REFERENCE = RESULTS / "wpo-game-cfd899cfe.csv"
INPUTS = {name: str(size) if size else "FASTA 400000" for name, size in CASES.items()}
HISTORICAL_BLOCKS = 6
REFERENCE_FIELDS = "workload input block wpo_ns c_ns load_flagged stdin_sha256 stdout_sha256".split()
CAPTURE_FIELDS = ("revision workload input block position arm elapsed_ms median_ms "
                  "load_before_1m load_after_1m stdout_sha256 binary_sha256").split()


def csv_rows(stream, fields):
    reader = csv.reader(stream, strict=True)
    require(next(reader, None) == fields, "unexpected CSV header")
    for values in reader:
        require(len(values) == len(fields), f"wrong number of columns at line {reader.line_num}")
        yield dict(zip(fields, values))


def stdin_hash(name):
    return "" if CASES[name] else (PINS / "input.400000.fa.sha256").read_text().strip()


def number(value, minimum, label):
    try:
        val = float(value)
    except ValueError as error:
        raise ValueError(f"{label}: missing or invalid number {value!r}") from error
    require(math.isfinite(val) and val >= minimum, f"{label}: invalid number {value!r}")
    return val


def read_reference(path):
    with path.open(encoding="utf-8", newline="") as stream:
        rows = list(csv_rows(stream, REFERENCE_FIELDS))
    cases = {name: {} for name in CASES}
    for row in rows:
        name = row["workload"]
        require(name in CASES and row["input"] == INPUTS[name], "historical input mismatch")
        require(row["stdin_sha256"] == stdin_hash(name) and row["stdout_sha256"] == expected(name),
                f"{name}: historical input/output digest mismatch")
        block = int(row["block"])
        require(block in range(HISTORICAL_BLOCKS) and block not in cases[name], "invalid block")
        require(row["load_flagged"] in ("0", "1"), "invalid load flag")
        require(int(row["wpo_ns"]) > 0 and int(row["c_ns"]) > 0, "invalid timing")
        cases[name][block] = row
    require(all(len(blocks) == HISTORICAL_BLOCKS for blocks in cases.values()), "missing block")
    return cases


def read_capture(path):
    with path.open(encoding="utf-8", newline="") as stream:
        rows = list(csv_rows(stream, CAPTURE_FIELDS))
    revisions = {row["revision"] for row in rows}
    require(len(revisions) == 1, "capture must have exactly one revision")
    revision = revisions.pop()
    require(re.fullmatch("[0-9a-f]{40}", revision), "invalid capture revision")
    schedule = {(str(block), str(pos)): arm for block, order in enumerate(orders())
                for pos, arm in enumerate(order)}
    seen, loads = set(), {}
    samples = {(name, arm): [] for name in CASES for arm in ARMS}
    for row in rows:
        name, arm = row["workload"], row["arm"]
        slot = (row["block"], row["position"])
        label = f"{name}/{arm}/block {slot[0]} position {slot[1]}"
        require(name in CASES and row["input"] == INPUTS[name], f"{label}: input mismatch")
        require(schedule.get(slot) == arm, f"{label}: unexpected block, position or arm")
        require((name, slot) not in seen, f"{label}: duplicate launch")
        seen.add((name, slot))
        require(row["stdout_sha256"] == expected(name),
                f"{label}: output digest mismatch")
        require(re.fullmatch("[0-9a-f]{64}", row["binary_sha256"]), f"{label}: invalid binary digest")
        load = tuple(number(row[field], 0, label) for field in ("load_before_1m", "load_after_1m"))
        require(load == loads.setdefault((name, slot[0]), load), f"{label}: inconsistent block load")
        elapsed = number(row["elapsed_ms"], 1e-6, label)
        reported = number(row["median_ms"], 1e-6, label)
        samples[name, arm].append((elapsed, reported, row["binary_sha256"]))
    require(len(seen) == len(CASES) * len(schedule), "incomplete nine-workload timing blocks")
    medians = {}
    for key, runs in samples.items():
        label = "/".join(key)
        require(len({run[2] for run in runs}) == 1, f"{label}: mixed binaries in one arm")
        elapsed = median(run[0] for run in runs)
        require(all(math.isclose(run[1], elapsed, rel_tol=1e-12) for run in runs),
                f"{label}: reported median does not match timing samples")
        medians[key] = elapsed
    load_values = [load for pair in loads.values() for load in pair]
    return revision, medians, (min(load_values), max(load_values))


def report(capture):
    reference = read_reference(REFERENCE)
    revision, medians, load = read_capture(capture)
    ratios = {"Earlier WPO": [], "WPO": [], "Experiment": []}
    flagged = sum(int(row["load_flagged"]) for blocks in reference.values() for row in blocks.values())
    lines = [
        "## Historical Game timings in milliseconds",
        "",
        f"At `cfd899cfe`, {flagged}/{len(CASES) * HISTORICAL_BLOCKS} measured blocks had load warnings.",
        f"At `{revision}`, one-minute load ranged from {load[0]:.2f} to {load[1]:.2f}.",
        "Each ratio uses the C median from its own session. The builds and host load differ.",
        "",
        "| Workload | Input | Earlier WPO | Earlier C | WPO | Experiment | C |",
        "|---|---|---:|---:|---:|---:|---:|",
    ]
    for name, blocks in reference.items():
        old, old_c = (median(int(b[key]) for b in blocks.values()) / 1e6 for key in ("wpo_ns", "c_ns"))
        wpo, experiment, c = (medians[name, arm] for arm in ("wpo", "experimental", "c"))
        ratios["Earlier WPO"].append(old / old_c)
        ratios["WPO"].append(wpo / c)
        ratios["Experiment"].append(experiment / c)
        values = " | ".join(f"{v:.3f}" for v in (old, old_c, wpo, experiment, c))
        lines.append(f"| {name} | {INPUTS[name]} | {values} |")
    lines.extend(["", "Geometric means relative to C: "
                  + "; ".join(f"{label} {geometric_mean(values):.3f}×" for label, values in ratios.items())])
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--capture", type=Path, default=CAPTURE, help="verified Game capture CSV")
    args = parser.parse_args()
    try:
        print(report(args.capture))
    except (OSError, ValueError, KeyError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
