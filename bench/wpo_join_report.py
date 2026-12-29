"""AI-authored offline checks for the paired standalone join experiment."""
import csv
import argparse
import math
from pathlib import Path
from statistics import median


HEADER = ("block,order,calls,checksum,vm_ms,machine_c_ms,vm_hits,vm_misses,"
          "machine_c_hits,machine_c_misses").split(",")


def summarize(lines):
    rows = csv.reader(lines, strict=True)
    if next(rows, None) != HEADER:
        raise ValueError("unexpected pair-join CSV columns")
    samples = []
    for block, row in enumerate(rows):
        order = "machine-c-first" if block % 2 else "vm-first"
        if len(row) != len(HEADER) or row[:4] != [str(block), order, "20000", "200040000"]:
            raise ValueError(f"unexpected work or order at block {block}")
        vm, machine = map(float, row[4:6])
        if not all(math.isfinite(t) and t > 0 for t in (vm, machine)):
            raise ValueError(f"invalid timing at block {block}")
        hits, misses = map(int, row[8:])
        if row[6:8] != ["0", "0"] or hits + misses != 20000 or not 0 <= misses <= 2000:
            raise ValueError(f"unqualified execution at block {block}")
        samples.append((vm, machine, hits, misses))
    if len(samples) != 12:
        raise ValueError("expected twelve paired blocks")
    vm, machine, hits, misses = zip(*samples)
    return dict(vm_ms=median(vm), machine_c_ms=median(machine),
                wins=sum(b < a for a, b in zip(vm, machine)),
                ties=sum(b == a for a, b in zip(vm, machine)),
                hits=sum(hits), misses=sum(misses))


def control(lines):
    """Separate process; no paired wins against either Bender arm."""
    rows = csv.reader(lines, strict=True)
    if next(rows, None) != ["block", "calls", "checksum", "c_ms"]:
        raise ValueError("unexpected C control columns")
    times = []
    for block, row in enumerate(rows):
        if len(row) != 4 or row[:3] != [str(block), "20000", "200040000"]:
            raise ValueError(f"unexpected C control work at block {block}")
        elapsed = float(row[3])
        if not math.isfinite(elapsed) or elapsed <= 0:
            raise ValueError(f"invalid C timing at block {block}")
        times.append(elapsed)
    if len(times) != 12:
        raise ValueError("expected twelve C control samples")
    return median(times)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pairs", type=Path)
    parser.add_argument("--control", type=Path)
    args = parser.parse_args()
    with args.pairs.open(newline="", encoding="ascii") as stream:
        report = summarize(stream)
    if args.control:
        with args.control.open(newline="", encoding="ascii") as stream:
            report["c_ms"] = control(stream)
    print(report)
