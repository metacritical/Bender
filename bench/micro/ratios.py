#!/usr/bin/env python3
"""AI-authored ratio tables computed from recorded benchmark receipts.

Every comparison printed here is derived from the JSON receipts; nothing is
typed in by hand. Supports the refresh.py layout (arm -> row -> ms) and the
tuned panel layout (row -> arm -> ms).
"""

import argparse
import json
import math
from pathlib import Path
from statistics import median

NAMES = ("recursion_fibonacci", "parse_integers", "userfunc_mandelbrot",
         "recursion_quicksort", "iteration_pi_sum", "matrix_statistics",
         "matrix_multiply", "print_to_file")
SHORT = ("fib", "parse", "mandel", "quicksort", "pi", "matrix_stats",
         "matrix_mult", "print")
LIBRARY_ROWS = ("matrix_statistics", "matrix_multiply")


def arms(path, name=None):
    """Return {arm: {row: ms}} for either receipt layout."""
    med = json.loads(Path(path).read_text())["medians_ms"]
    if NAMES[0] in med:                      # row -> arm (tuned panel)
        selected = name or list(med[NAMES[0]])
        return {arm: {row: med[row][arm] for row in NAMES} for arm in selected}
    return {arm: med[arm] for arm in (name or med)}   # arm -> row


def geomean(values):
    return math.exp(sum(math.log(v) for v in values) / len(values))


def report(reference, arm, rows):
    ratios = {row: rows[arm][row] / rows[reference][row] for row in NAMES}
    total = sum(rows[arm].values()) / sum(rows[reference].values())
    algorithmic = [r for r in NAMES if r not in LIBRARY_ROWS]
    alg = sum(rows[arm][r] for r in algorithmic) / sum(rows[reference][r] for r in algorithmic)
    logs = {r: math.log(ratios[r]) for r in NAMES}
    span = sum(logs.values())
    print(f"reference: {reference}   arm: {arm}")
    print(f"{'row':14}{'arm ms':>10}{'ref ms':>10}{'ratio':>8}{'log-gap':>9}")
    for row, short in zip(NAMES, SHORT):
        print(f"{short:14}{rows[arm][row]:10.4f}{rows[reference][row]:10.4f}"
              f"{ratios[row]:8.2f}{100 * logs[row] / span:8.1f}%")
    print(f"{'total':14}{sum(rows[arm].values()):10.3f}{sum(rows[reference].values()):10.3f}{total:8.2f}")
    print(f"geomean {geomean(ratios.values()):.2f}x   median {median(ratios.values()):.2f}x"
          f"   six algorithmic rows {alg:.2f}x")
    return ratios


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("receipt", type=Path)
    p.add_argument("--arm", default="bender-native")
    p.add_argument("--reference", default="julia")
    p.add_argument("--tuned", type=Path, help="optional tuned-panel receipt")
    p.add_argument("--tuned-arm", default="combined_amortized_mandel_fib_frame_array_regions")
    args = p.parse_args()
    rows = arms(args.receipt)
    report(args.reference, args.arm, rows)
    if args.tuned:
        tuned = arms(args.tuned, [args.tuned_arm, args.reference])
        print()
        report(args.reference, args.tuned_arm, tuned)
