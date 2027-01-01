# Stage 1 AOT loop peers

Read the [historical ARM64 measurements](../../docs/benchmark-legacy.md#arm64-code-generation)
alongside the [backend diagram](../../docs/architecture.md#how-an-application-reaches-machine-code).
Each sample times a batch inside the process after warm-up. With
`32768 512`, the kernel is called 512 times, cycling through 64 lengths
from 32,768 down to 32,705. That is 16,761,088 source loop iterations.
The timer includes dispatch and accumulation of the returned values.
Compiler startup, linking and the warm-up calls are outside it.

The `combined` variant in `bench/wpo_arm64_math.py` enables `RANGES`,
`EDGE_FACTS` and `RECOVERY_COPIES` together with `ARM64_FAST` and
`NAN_CHAIN` (all prefixed `BENDER_WPO_MACHINE_`). `DOUBLE` is a
separate experiment. The [libtcc prototype](../../docs/benchmark-performance.md#what-the-linker-experiment-tested)
used an external driver and cannot be selected with these Make targets.

## Experimental direct ARM64 optimizations

These AI-authored experiments (OpenAI GPT-6.3 Astra) follow Pankaj
Doharey's direction for Bender, a one-developer, AI-assisted project
derived from Janet. The production defaults are unchanged. Set each
switch to exactly `1` at build time and use `--no-incremental`.

- `BENDER_WPO_MACHINE_RANGES` shares a bounded interval analysis across
  resumable machine C and direct ARM64 bodies. Checked inputs exclude
  NaNs but can include infinities. The analysis keeps nonnegative lower
  bounds of zero or one and discards a growing upper bound at a join.
  A counter initialized from a nonnegative integer and incremented only
  after successful polls is bounded by its initial maximum plus 65,536
  times its largest increment. A second pass bounds sums of those
  counters. Both proofs require an exact integer bound at most 2^52.
  The adapter also guards gradual underflow. A strict comparison with a
  nonnegative value proves positivity on the taken edge; scaling by a
  factor of at least one preserves it, while squaring could underflow.
  For example a square can be infinite, yet one plus the square cannot
  be zero. Only redundant guards disappear. A deferred NaN still needs
  a final check. Division, evaluation order and polling remain intact.
- `BENDER_WPO_MACHINE_EDGE_FACTS` recovers a Boolean as a literal when
  every incoming path proves the same comparison outcome for that slot.
  This lets ARM64 branch on flags when the comparison has no other use.
- `BENDER_WPO_MACHINE_RECOVERY_COPIES` propagates raw numeric moves in
  resumable ARM64 bodies. Original poll roots remain live before all
  simultaneous writes. The edge scheduler breaks FP register cycles
  with reserved `d31`, retaining snapshots for checked conversions.
  The compiler rebuilds liveness and rechecks the
  frame recipes; it retries the original body on refusal.
- `BENDER_WPO_MACHINE_DOUBLE` replaces either `2.0*x` or `x*2.0` with
  `x+x` in validated numeric machine blocks. The exact positive literal
  must reach the multiply in that block. Both operations round the same
  exact real result once, including overflow, and preserve signed zeros
  and infinities. The input expression still runs once. No division or
  poll moves. Recovery roots and successor reads keep needed literals
  live. Both machine C and ARM64 consume the revalidated result; ordinary
  generated C may select another lowering. See the
  [numeric comparisons](../bytecode-coverage/README.md#numeric-comparisons).
- `BENDER_NATIVE_U32_REM` is a separate generated-C experiment on GCC
  and Clang binary64 AArch64 and x86-64. It selects unsigned remainder
  for exact uint32 dividends (including +0) and positive uint32 divisors.
  A preceding constant load supplies only a hint. The current divisor must
  match, including on resumed entry. Other operands, including negative
  zero, use the original helper. Unsupported targets use that helper too.

For a native Apple Silicon host with Clang, Python 3.10+, SBCL, objdump
and LLDB with local debugging enabled, run from the repository root:

```sh
make clean
export CC=clang NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 BENDER_NO_PROFILE=1
make -j8 all build/bender.h
build/bender -v
make test-wpo-aot-math
BENDER_NATIVE_U32_REM=1 make test-wpo-state test-native-int-ops
make bench-wpo-arm64-math ARGS="--out $HOME/bender-arm64-run"
make bench-wpo-u32-rem ARGS="--out $HOME/bender-rem-run"
```

Use fresh private output directories. The loop runner compares ranges,
edge facts and recovery copies individually and together. It also tests the
earlier compact instruction and NaN chain switches together and measures
doubling on both three- and five-switch builds. It uses production WPO with PGO and
JIT disabled, native Clang C, declared SBCL and the VM. Each process
warms up for 64 calls and times 512 calls as below. Checksum validation,
forced fallback, object-to-linked instruction checks and LLDB entry
probes are separate from timing. `--baseline DIR` adds the default direct
executable from a previous run with matching inputs, sources and checksums.
The FASTA runner separately times 12 alternating pairs of fresh processes
at N=700000, including startup and output capture. Every output must
match the repository SHA-256 pin. These measurements have different
denominators and should be reported separately.

## Bender and SBCL validation panel

The AI-authored `bench/spec_lisp_loops.py` runner uses these same three
binary64 kernels and rejects any checksum difference from a Bender source
run. Use Python 3.10+, SBCL and a native-executor toolchain. From the root:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
build/bender -v
make -s NATIVE_EXECUTORS=1 bench-spec-lisp-loops > build/lisp-loops.json
```

The five modes are Bender source, AOT, AOT + WPO, SBCL with its default
optimization policy and SBCL with the declarations in `loops.lisp`.
The default SBCL peer removes the optimization and type declarations
while retaining `notinline` and the double literals. Both use compiled
FASLs. Each process warms each kernel with 64 calls then times 512 calls
at lengths 32,768 down to 32,705, repeated eight times. Ten blocks balance
execution order. The JSON includes all timings, checksums and medians.
Compilation and startup are excluded. This measures end-to-end loop
execution within each process; no particular native path is required.

### AI-run baseline, 30 December 2026

On an Apple M2 Pro (macOS 26.6.2, ARM64), Bender `282b46f1e` and SBCL
2.6.11 returned identical checksums for all three kernels in all ten
blocks. Median milliseconds, lower is faster:

| Kernel | Bender source | Native AOT | AOT + WPO | SBCL default | SBCL declared |
|---|---:|---:|---:|---:|---:|
| Reduction | 92.058 | 15.637 | 15.496 | 103.609 | 15.466 |
| Midpoint | 398.656 | 15.942 | 15.392 | 241.890 | 20.634 |
| Swap | 112.189 | 15.303 | 15.552 | 98.650 | 15.462 |

WPO beat declared SBCL in 3/10 reduction, 10/10 midpoint and 3/10 swap
blocks. The native medians were close on reduction and swap. SBCL with
default settings beat Bender source on midpoint and swap. These small
numeric loops say little about allocation, symbolic operations or whole
applications. This baseline predates integration of the WPO changes.
[Historical timings, order and checksums](../results/spec-lisp-loops-282b46f1e.json).
See [application results](../../docs/benchmarks.md) for the integrated build.

### Check native execution separately

At `d44abaabd` the AI-run instrumented AOT and WPO builds each reported
four frame executors, 527,997,912 native operations, 2,252 interpreted
operations and 1,734 VM exits across all three kernels including warm-up.
Both returned the original checksums. These are Bender runtime counters,
not hardware instruction counts. The generated midpoint executor checked
types and bounds before using unboxed numeric variables in a loop. Neither
build used Spec declarations. Small timing differences alone cannot
establish a WPO improvement. Reproduce after the clean build above:

```sh
export BENDER_NO_PROFILE=1 BENDER_WPO_SITES=1
for flag in --no-wpo --wpo; do
  build/bender build bench/aot-loops/loops.ben --release "$flag" \
    --no-incremental --no-pgo -o "build/explain$flag"
  "build/explain$flag" --work-profile "build/explain$flag.json" 32768 512
done
```

## Linked application comparison

Use a Clang host with native executors, Python 3, SBCL and Chez Scheme
(`chez`, `chezscheme` or `CHEZ_BIN`). Run each command separately from the
repository root. Choose a new output directory for each run.

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-aot-machine
make NATIVE_EXECUTORS=1 bench-wpo-aot-loops ARGS="--out build/aot-loops"
```

The AI-authored [runner](../wpo_aot_loops.py) checks [the application](loops.ben)
against the interpreter and forced fallback. Separate instrumented images
must report all expected machine entries and zero machine misses. The timed
images omit site events and must match the corresponding probe builds'
weighted-site counts. Each trained image uses VM observations from 64
calls at `n=500`. All Bender arms disable JIT and time slicing.

The default timed comparison uses `n=20000`, 512 calls, 14 serial blocks
and seven arms. On AArch64 macOS or Linux with an AArch64-capable `objdump`
(or `llvm-objdump`), add `--arm64` to include `machine-arm64` and
`trained-arm64` alongside the portable machine arms. The nine-arm comparison
uses 18 serial blocks. Each design places each arm in each position twice,
with every ordered pair adjacent twice. The runner requires the physical
selection for every kernel and checks the linked executor calls to the
physical poll-view assembly in both probe and timed images.

For a separate nine-arm comparison, use
`make NATIVE_EXECUTORS=1 bench-wpo-aot-loops ARGS="--predicates --out ../predicate-loops"`.
This adds `machine-predicates` and `trained-predicates` to the default
arms. The AI-authored runner requires an integer comparison result and
direct branch in each generated machine body. Compare each against
its matching boxed machine C arm and keep ordinary WPO as the application
baseline. Clang can optimize the two forms to identical instructions.
Export a complete run with `python3 -B bench/wpo_predicate_report.py
../predicate-loops/results.json ../predicate-loops.csv`. The AI-authored
exporter checks the recorded settings, build receipts, machine counts,
timing order and medians. It does not independently reconstruct executables
from their hashes. Rerun the offline checks with
`python3 -B bench/test_wpo_predicate_report.py`.

Add `--nan-chain` independently to enable `BENDER_WPO_MACHINE_NAN_CHAIN=1`
for every machine variant in the selected comparison. With `--arm64`, use
`--fast` for compact guards and branches and `--copies` for raw copy
propagation before register assignment. These two flags affect the physical
arms only. Add `--verify-only`
for a 64-call correctness check without timing blocks. For example, after
building the compiler:

```sh
python3 bench/wpo_aot_loops.py --out build/aot-loops-arm64-check --arm64 --nan-chain --verify-only
```

`results.json` records the selected options, checksums, machine hit counts,
build identities and linked physical call evidence, plus individual times
and load averages for timed comparisons. These controls are unscored.
Run the AI-authored CLI, ordering and disassembly unit checks with
`python3 -m unittest discover -s bench -p test_wpo_aot_loops.py`.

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
