"""AI-authored phase regression screen. A slowdown prompts investigation."""
import csv
import math
from pathlib import Path
from statistics import median
import sys


def read(path):
    cells = {}
    with Path(path).open(newline="") as stream:
        for row in csv.DictReader(stream):
            key = row["suite"], row["workload"], row["arm"]
            if key in cells:
                raise ValueError(f"duplicate cell {key}")
            cells[key] = row
    return cells


def timing(row):
    if not row or row["status"] != "accepted":
        return None
    samples = [float(s) for s in row["samples_ms"].split(";")]
    if len(samples) != 5 or not all(math.isfinite(x) and x > 0 for x in samples):
        raise ValueError("expected five positive finite blocks")
    return median(samples)


def compare(before, after, output):
    writer = csv.writer(output)
    writer.writerow(["suite", "workload", "arm", "before_ms", "after_ms",
                     "change_pct", "load_flagged", "status", "concurrent"])
    matched = alerts = 0
    for key in sorted(before.keys() | after.keys()):
        if not key[2].startswith("bender"):
            continue
        left, right = before.get(key), after.get(key)
        a, b = timing(left), timing(right)
        concurrent = any(int((row or {}).get("jobs") or 1) > 1 for row in (left, right))
        flagged = any(int((row or {}).get("load_flagged_blocks") or 0)
                      for row in (left, right))
        change = ""
        if a and b:
            matched += 1
            change = f"{100 * (b / a - 1):+.5f}"
            status = "slower" if b > a else "matched"
            if concurrent or flagged or b > a:
                alerts += 1
        elif a:
            status = "lost"
            alerts += 1
        else:
            status = "new" if b else "unscored"
        writer.writerow([*key, a, b, change, flagged, status, concurrent])
    return matched, alerts


if __name__ == "__main__":
    count, review = compare(read(sys.argv[1]), read(sys.argv[2]), sys.stdout)
    print(f"{count} matched Bender cells; {review} require review", file=sys.stderr)
    sys.exit(2 if not count else int(bool(review)))
