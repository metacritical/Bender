# Stage 1 AOT loop peers

## Linked application comparison

Use a Clang host with native executors, Python 3, SBCL and Chez Scheme
(`chez`, `chezscheme` or `CHEZ_BIN`). Run each command separately from the
repository root. Choose a new output directory for each run.

```sh
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-aot-machine
make NATIVE_EXECUTORS=1 bench-wpo-aot-loops ARGS="--out build/aot-loops"
```

The AI-authored [runner](../wpo_aot_loops.py) checks [the application](loops.ben)
against the interpreter and forced fallback. It builds separate instrumented
images to measure machine entries, then checks that timed images omit site
events and match the same weighted-site counts. Both trained builds use VM
observations from 64 calls at `n=500`. All Bender arms disable JIT and
time slicing. The timed comparison uses `n=20000`, 512 calls, 14 serial
blocks and seven arms. Each arm occupies each position twice and each
ordered pair occurs twice as adjacent arms. `results.json` retains individual
times, load averages, checksums, machine counts and build identities.
Add `--verify-only` inside `ARGS` for a 64-call correctness check.
These controls are unscored.

## Peer contract

These AI-authored C, SBCL, and Chez Scheme implementations mirror `reduction`,
`midpoint`, and `swap` at the end of [`../wpo_semantic_loops.ben`](../wpo_semantic_loops.ben).
The kernel bounds, counters, and numeric state are binary64. The midpoint
keeps both inner divisions and the final division; the reduction and swap
execute their loops for every input.

Pass two decimal integers, `n` and `calls`, each at most `9007199254740991`
(`2^53 - 1`). Use `n >= 64` so all warmup midpoint denominators are positive,
and `calls >= 0`. Each kernel first runs 64 untimed calls. Its timed batch
starts with a fresh binary64 zero and adds the returns from `n - (i % 64)` in
order for `i = 0` through `calls - 1`. Both batches start their input sequence
at `n`.

Each executable emits exactly three headerless rows:
`kernel,16-hex-digit-binary64-bits,elapsed_ms`. The lowercase bits are in
most-significant-digit order regardless of host byte order. C uses
`CLOCK_MONOTONIC`, SBCL uses `get-internal-real-time`, and Chez uses
`time-monotonic`. The elapsed time covers the batch, including input
generation, dispatch, and accumulation. Compilation, runtime startup, warmup,
and result formatting are outside the measurement.

## Build and run

From the repository root, with native 64-bit tools:

```sh
build=$(mktemp -d "${TMPDIR:-/tmp}/bender-aot-loops.XXXXXX")

"${CC:-clang}" -std=c11 -O3 -fno-fast-math -ffp-contract=off \
    -Wall -Wextra -Wpedantic -Werror \
    bench/aot-loops/loops.c -o "$build/loops-c"

sbcl --noinform --no-userinit --no-sysinit --non-interactive \
    --eval "(compile-file \"bench/aot-loops/loops.lisp\" :output-file \"$build/loops.fasl\")"

chez --script /dev/stdin bench/aot-loops/loops.ss "$build/loops.so" <<'SCHEME'
(import (chezscheme))
(parameterize ([optimize-level 3])
  (apply compile-file (cdr (command-line))))
SCHEME

"$build/loops-c" 20000 64 > "$build/c.csv"
sbcl --noinform --no-userinit --no-sysinit --script "$build/loops.fasl" \
    20000 64 > "$build/sbcl.csv"
chez --script "$build/loops.so" 20000 64 > "$build/chez.csv"
```

The supported C flags above disable reassociation and contraction and require
binary64 evaluation without excess precision. `CC=gcc-16` can be used for the
same build command. SBCL sets `speed 3`, `safety 1`, and `float-accuracy 3` in
the source; Chez uses explicit binary64 primitives at optimize level 3.
Qualification used native arm64 on macOS 26.6.2 (25G83): Apple Clang 21.0.0
(`clang-2100.5.3.3`), Homebrew GCC 16.2.0, SBCL 2.6.11, and Chez Scheme 10.4.1.

## Checksum qualification

For `n=20000`, `calls=64`, all four tested compiler/runtime configurations
matched column `checksum` of [`../results/wpo-c-polls-e7521352a.csv`](../results/wpo-c-polls-e7521352a.csv)
after decoding the C hexadecimal-float values into binary64:

| Kernel | Binary64 bits |
| --- | --- |
| reduction | `4207c40155000000` |
| midpoint | `406921fb544b5b69` |
| swap | `4058000000000000` |

To reproduce the check after running the commands above:

```sh
python3 - "$build" <<'PY'
import csv
from pathlib import Path
import struct
import sys

expected = {}
with open("bench/results/wpo-c-polls-e7521352a.csv", newline="") as reference:
    for row in csv.DictReader(reference):
        if (row["max_n"], row["native_hits_per_arm"]) == ("20000", "64"):
            bits = struct.pack(">d", float.fromhex(row["checksum"])).hex()
            assert expected.setdefault(row["kernel"], bits) == bits
assert tuple(expected) == ("reduction", "midpoint", "swap")

for peer in ("c", "sbcl", "chez"):
    with (Path(sys.argv[1]) / f"{peer}.csv").open(newline="") as output:
        rows = list(csv.reader(output))
    assert [(kernel, bits) for kernel, bits, _ in rows] == list(expected.items()), peer
    assert all(float(elapsed_ms) >= 0 for _, _, elapsed_ms in rows), peer
    print(f"{peer}: checksum match")
PY
```
