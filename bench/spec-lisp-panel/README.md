# Bender / SBCL application panel

This AI-authored panel complements [the three binary64 loops](../spec_lisp_loops.py)
with eight single-threaded kernels. It compares identical workloads under
three Bender execution modes and two SBCL compilation policies. It produces
per-kernel measurements without an overall score.

## Reproduce

Use a 64-bit host with Python 3.8+, SBCL on `PATH`, and the Bender build
toolchain (including the native C compiler). From the repository root in a
dedicated checkout:

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
python3 bench/spec-lisp-panel/run.py --smoke
python3 bench/spec-lisp-panel/run.py > panel.json
```

Verify the Bender revision before measuring. Run the full command on an
otherwise idle host. The runner uses the existing `build/bender`, clears
inherited `BENDER_*` options, sets `BENDER_NO_PROFILE=1` and the repository
library path, and builds applications in a fresh temporary directory.
`--smoke` checks one full-size block and omits the median summary.

* `source`: `build/bender` running `panel.ben` with its normal execution policy.
* `aot`, `wpo`: the same file built with `--release --no-pgo --no-incremental`
  and respectively `--no-wpo` or `--wpo`. Both modes allow VM fallback;
  these labels describe build options, not per-function native coverage.
* `default`, `declared`: SBCL `compile-file` on `panel.lisp`, no user or
  system init files, executed via `--script` on each FASL. `declared` enables
  `#+panel-declared` type declarations and `(speed 3) (safety 1) (debug 0)`.
  Both use the same algorithms and data structures.

## Work and checksums

Each row gets one untimed warm-up at seed 0 and a forced GC. The timer then
covers the entire batch, including input construction, allocation, any
automatic GC, checksum work and result accumulation. Seeds run from 0 through
`calls - 1`. The drivers use `os/clock :monotonic` and `get-internal-real-time`.
Compilation, process startup, forced GC and printing are excluded.

| Kernel | Size × calls | Work per call | Expected batch sum |
| --- | ---: | --- | ---: |
| fib | 26 × 8 | Naive recursion, alternating 26 and 25 | 785672 |
| tak | 18 × 32 | Takeuchi on (18, 12, 6) plus the seed on each argument | 720 |
| binary-trees | 12 × 128 | Allocate and count every node, alternating depth 12 and 11 | 786304 |
| hash-lookup | 4096 × 8 | Populate numeric keys; stride 73 over twice the key range for 65,536 probes, half misses | 1610874880 |
| closures | 2048 × 8 | Store captured adders and call each 32 times through an array | 17718050816 |
| symbols | 8192 × 16 | Prepend interned operation symbols to a list and interpret it eight times modulo 65537 | 660458 |
| sorting | 8192 × 6 | Park–Miller sequence, low 16 bits, in-place midpoint quicksort | 8788947813792 |
| matrix | 64 × 8 | Row-major square matrix multiplication in i,k,j order | -109971 |

Sorting and matrix results weight every output by its one-based linear index.
Matrix entries are small multiples of 1/8, so the binary64 result scaled by
64 is exactly integral. All checksums fit within binary64's exact integer
range. SBCL uses integers for discrete work and double-float arrays for the
matrix; Bender uses numbers and ordinary arrays. Tree nodes are Bender
two-slot arrays or Lisp conses; list cells are two-slot tuples or conses.
These choices affect allocation and dispatch costs.

The Python runner computes warm-up and batch checksums independently, using
closed forms, memoization, built-in sorting and integer dot products where
applicable. Every process must report all eight rows exactly once with
matching checksums and positive finite elapsed times. Failures exit nonzero.
Checksums are aggregate consistency checks; they do not prove that every
individual output element agrees.

Full runs use ten sequential blocks with a fresh process per mode per block.
The five-mode Williams design from [the loop harness](../wpo_aot_loops.py)
balances mode positions and adjacent pairs. Kernel order is fixed in each
process. JSON on stdout includes versions, platform, SHA-256 file identities,
`cases` as `[size, calls]`, `checksums` as `[warm, batch]`, and `blocks`
with execution `order` and `ms[mode][kernel]`. `median_ms[kernel][mode]`
is the median batch duration in milliseconds across blocks.

## Fixture origins

The drivers adapt fib, quicksort and matrix multiplication from the
[Bender](../micro/upstream/bender/perf.ben) and
[SBCL](../micro/upstream/sbcl/perf.lisp) microbenchmarks, tak from the
[Stalin ports](../stalin/ports/), and allocation/traversal from the
[Bender](../benchmarksgame/binary-trees.ben) and
[SBCL](../benchmarksgame/sbcl/binary-trees.lisp) binary-trees fixtures.
Both quicksort implementations bound partition scans explicitly: the
unbounded fixture pattern triggered an undeclared `NX_EDGE()` in generated
C at `2b8e35232`. Workload sizes, inputs, harness and checksums are specific
to this panel.

## Scalar recursive call experiment

The experimental build switch `BENDER_NATIVE_RECURSIVE_FP_COUNT=1` lets the
native recursive executor keep the scheduler countdown in its calling
convention's floating-point representation. It applies to extended plans
with more than one self-call site and no array parameters. The runtime
already uses this representation for ordinary scalar plans. An enabled
quantum is an exactly representable integer; a disabled quantum is positive
infinity. Each original call and backward edge still tests for suspension.
This switch is off by default.

The AI-authored diagnostic compares production builds with only the switch
changed, and the panel's default and fixnum-declared SBCL programs. It
checks the timed executables' linked Tak helpers with LLDB and disassembles
the loaded SBCL functions. All eight kernels must agree with the panel's
checksums. A separate fixture with the same Tak bytecode must match the
interpreter's parked PCs, recovery after GC, interrupt and cancellation
results, signed zero, and stack-limit behavior.

On macOS ARM64 with Apple Clang, LLDB, Python 3 and SBCL installed:

```sh
make clean
make -j6 CC=clang NATIVE_EXECUTORS=1 all build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-recursive-count-lowering ARGS="--out $PWD/build/tak-count"
```

Use a new output directory for each run. `results.json` records the raw
in-process times, order, load and binary hashes; `*.asm`, `*.stack`,
`*-native/native.c` and `recovery.txt` record the checked paths.

An AI-run [eight-block test at `6fa062b32`](../results/recursive-count-6fa062b32.json)
on the M2 Pro gave these medians for the same 32 Tak calls:

| Production, switch off | Production, switch on | SBCL default | SBCL declared |
| ---: | ---: | ---: | ---: |
| 17.777 ms | 4.448 ms | 16.105 ms | 3.223 ms |

The switch-on build was faster in all eight paired blocks; its median was
still **1.38×** the declared SBCL time. One-minute host load was about 6.25.
The other seven kernels had identical generated C outside Tak; the
experiment doesn't show an application-wide speedup.

The Bender bytecode at PCs 5, 8 and 11 calls the same closure three times;
PC 15 jumps back for the tail call. Both linked Bender helpers had three
direct recursive calls. With the switch off, each call crosses between the
integer decrement and the floating-point countdown passed to and returned
by the child. With it on, that helper contains no `fcvtzs` or `scvtf`.
Both still compare binary64 inputs, check stack capacity, and poll. Declared
SBCL compared tagged fixnums, emitted three direct calls and branched back
for the fourth; default SBCL called generic comparison and subtraction
routines. Removing the countdown conversions and their associated branches
accounts for a measurable part of the time here; the remaining difference
has not been isolated.

### Other kernels: isolated lowering experiments

The AI-authored `test-panel-lowering` driver keeps the Tak switch on. It
compares six Bender executables from the same compiler: a baseline and one
for each of `BENDER_NATIVE_CAPTURED_ADD` (a live unary numeric closure),
`BENDER_NATIVE_RECURSIVE_NIL_RETURN` (a self-recursive body with only nil
returns), `BENDER_NATIVE_TUPLE_READ` (an in-bounds callable tuple),
`BENDER_NATIVE_NUMBER_KEY_GET` (a numeric table key), and
`BENDER_NATIVE_FILL_PAIR` (a two-element array fill). All five experiments
are off unless individually enabled with `=1` when building the image.
The inputs, algorithms and user declarations are unchanged.

On macOS ARM64 with Apple Clang, LLDB, Python 3 and SBCL:

```sh
make clean
make -j6 CC=clang NATIVE_EXECUTORS=1 all build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-panel-lowering ARGS="--out $PWD/build/panel-lowering"
```

Use a fresh output directory. The driver checks every checksum against
`run.py`, replays closures, tuples, table misses, sorting errors and parked
fibers against the interpreter, then records the baseline PC census, linked
assembly and debugger stops. It measures all eight kernels in every block,
including both SBCL builds. `results.json` contains the individual batches,
order, load and hashes. Keep the complete directory for the raw evidence.
