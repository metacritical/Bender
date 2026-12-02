"""AI-authored, unscored numerical comparison of ordered products vs small DGEMM."""

import argparse
from collections import defaultdict
import ctypes as ct
from dataclasses import dataclass
import os
from pathlib import Path
import struct
import sys

from small_check import records


@dataclass
class Summary:
    calls: int = 0
    elements: int = 0
    different_bits: int = 0
    max_abs_error: float = 0.0

    def compare(self, ordered, actual):
        count = len(actual)
        reference = struct.unpack(f"<{count}d", ordered)
        actual_bits = struct.pack(f"<{count}d", *actual)
        self.calls += 1
        self.elements += count
        self.different_bits += sum(
            actual_bits[i:i + 8] != ordered[i:i + 8] for i in range(0, len(ordered), 8)
        )
        self.max_abs_error = max(self.max_abs_error, max(abs(x - y) for x, y in zip(actual, reference)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="canonical.bin from small_check.py")
    parser.add_argument("--blas", default=os.getenv("BENDER_BLAS_LIB") or (
        "/System/Library/Frameworks/Accelerate.framework/Accelerate" if sys.platform == "darwin" else None
    ))
    args = parser.parse_args()
    if not args.blas:
        parser.error("set --blas or BENDER_BLAS_LIB to a library with cblas_dgemm")
    os.environ.update(OPENBLAS_NUM_THREADS="1", VECLIB_MAXIMUM_THREADS="1", OMP_NUM_THREADS="1")
    dgemm = ct.CDLL(args.blas).cblas_dgemm
    integer, real, ptr = ct.c_int, ct.c_double, ct.POINTER(ct.c_double)
    dgemm.argtypes = [integer] * 6 + [real, ptr, integer, ptr, integer, real, ptr, integer]
    dgemm.restype = None
    results = defaultdict(Summary)

    def compare(name, bits, expected, inner, n, gram):
        count = len(bits) // 8
        a = (real * count)(*struct.unpack(f"<{count}d", bits))
        c = (real * (n * n))()
        dgemm(101, 112 if gram else 111, 111, n, n, inner, 1.0, a, n, a, n, 0.0, c, n)
        results[name].compare(expected, c)

    trial = {}
    for tag, bits in records(args.trace):
        if tag.startswith("trace.") or tag in ("trial.P", "trial.Q"):
            trial.setdefault(tag, []).append(bits)
        if tag == "trial.Q":
            for i, (block, inner, n) in enumerate((("P", 5, 20), ("Q", 10, 10))):
                g, g2, g4 = (trial[f"trace.{kind}"][i] for kind in ("gram", "square", "fourth"))
                # Feed DGEMM the ordered pipeline's actual operands at each
                # stage. Do not propagate the differences from prior DGEMMs.
                compare(f"{block}.gram", trial[f"trial.{block}"][0], g, inner, n, True)
                compare(f"{block}.square", g, g2, n, n, False)
                compare(f"{block}.fourth", g2, g4, n, n, False)
            trial.clear()
    if trial or len(results) != 6 or not all(s.calls == 1000 for s in results.values()):
        raise ValueError("expected exactly 1000 complete trials in the ordered trace")
    print(f"Unscored, no timing; identical operands per product; BLAS: {args.blas}")
    print("stage,calls,outputs,different_bits,max_abs_error")
    for name, s in results.items():
        print(f"{name},{s.calls},{s.elements},{s.different_bits},{s.max_abs_error:.9g}")


if __name__ == "__main__":
    main()
