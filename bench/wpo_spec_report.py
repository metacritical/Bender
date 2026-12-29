"""AI-authored export of a completed clean Spec run, with milliseconds and launch orders."""
import argparse
import csv
import json
from pathlib import Path
import statistics


def export(directory, destination):
    def read(path):
        return json.loads((directory / path).read_text())

    build = read("build.json")
    revision = build["revision"]
    layout = read("layout/results.json")
    guard = read("guard.json")
    signed = read("signed.json")
    if (not all(r["revision"] == revision for r in (layout, guard, signed))
            or layout["bender"]["version"] != build["compiler"]
            or not revision.startswith(build["compiler"].split("-")[-1])
            or layout["bender"]["sha256"] != guard["compiler"]
            or guard["compiler"] != build["sha256"]["bender"]):
        raise ValueError("inconsistent compiler identity")
    rows = []

    def panel(label, n, blocks, medians, count):
        if len(blocks) != count or any(set(b) != set(medians) for b in blocks):
            raise ValueError(f"incomplete panel: {label}")
        for arm, median in medians.items():
            if statistics.median(b[arm] for b in blocks) != median:
                raise ValueError(f"median mismatch: {label}/{arm}")
        for block, samples in enumerate(blocks, start=1):
            for position, (arm, ms) in enumerate(samples.items(), start=1):
                if not 0 < ms < float("inf"):
                    raise ValueError("invalid timing")
                rows.append([revision, label, n, block, position, arm, f"{ms:.6f}"])
        print(label, {arm: round(ms, 3) for arm, ms in medians.items()})

    panel("guarded-update", guard["iterations"], guard["blocks_ms"], guard["median_ms"], 8)
    panel("signed-fannkuch", signed["n"], signed["blocks_ms"], signed["median_ms"], 10)
    for name in ("fannkuch", "nbody"):
        data = layout["workloads"][name]
        for arm, result in data["checks"].items():
            if arm == "check_vm":
                continue
            for mode, run in result.items():
                n = data["perf_n"] if mode == "performance" else data["check_n"]
                if run["stdout_sha256"] != data["expected"][str(n)]["sha256"]:
                    raise ValueError(f"output mismatch: {name}/{arm}/{mode}")
        blocks = []
        for b in layout["blocks"]:
            samples = b["samples_ms"][name]
            if list(samples) != b["order"]:
                raise ValueError("order mismatch")
            blocks.append(samples)
        panel(name, data["perf_n"], blocks, layout["median_ms"][name], 12)
    with destination.open("x", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["revision", "experiment", "n", "block", "position", "arm", "elapsed_ms"])
        writer.writerows(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    export(args.directory, args.destination)
