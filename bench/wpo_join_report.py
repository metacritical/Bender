"""AI-authored offline checks for the paired standalone join experiment."""
import csv
import math
from pathlib import Path
from statistics import median
import sys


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


if __name__ == "__main__":
    with Path(sys.argv[1]).open(newline="", encoding="ascii") as stream:
        print(summarize(stream))
