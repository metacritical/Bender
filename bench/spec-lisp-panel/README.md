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

#### Measured at `690845229` (local experiment)

Warm in-process batch medians in milliseconds, eight blocks on an M2 Pro,
Apple Clang 21 and SBCL 2.6.11. Each column entry under *one change* is a
different executable compared with the same Tak-enabled baseline. One-minute
load was 7.35–7.77. These are not production aggregates.

| Batch | Baseline | One change | Faster pairs | SBCL default | SBCL declared |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorting | 15.080 | 4.309 | 8/8 | 11.458 | 6.571 |
| Closures | 30.062 | 17.131 | 8/8 | 3.367 | 2.790 |
| Symbols | 27.462 | 25.362 | 8/8 | 7.688 | 3.977 |
| Hash lookup | 16.931 | 16.480 | 7/8 | 13.611 | 7.633 |
| Binary trees | 26.644 | 25.929 | 7/8 | 9.675 | 4.724 |
| Fib (control) | 3.868 | — | — | 14.732 | 4.856 |
| Matrix (control) | 4.909 | — | — | 29.725 | 4.974 |
| Tak (control) | 4.296 | — | — | 15.546 | 3.089 |

- **Sorting:** the ordinary image already runs native light frames. Its
  `qsort!` ends at bytecode PC 41 with `retn`. Admitting an exclusively
  nil-returning recursive body lets it use the existing numeric array
  executor, including its bounds, element, poll and reconstruction guards.
  LLDB stopped in `nf_10` in the baseline and `nr10_level` with the switch;
  the latter calls itself directly. Declared SBCL keeps integer indices but
  its simple vector has general elements: the partition comparisons still
  call `TWO-ARG-<` and `TWO-ARG->`. This result does not establish a win
  against a specialized numeric-vector Lisp implementation.
- **Closures:** PC 20 indexes the function array; PC 21 calls its result
  with the loop index. In the instrumented baseline PC 21 dispatched to
  the VM on **589,824 of 589,824 visits**, including warm-up. The callee is
  `ldu; add; ret`. The candidate checks the live words and detached
  environment, reads this closure's capture, checks the VM frame/GC
  conditions and polls. LLDB stopped on its binary64 `fadd` called from
  `nx_8`. Declared SBCL loads the function from the vector, makes an
  indirect call and adds integers with overflow handling. It does not
  inline every closure. The Bender guard removes a real cost but the batch
  still takes 6.14 times the declared SBCL time.
- **Symbols:** PCs 19 and 38 each read a callable tuple 1,114,112 times.
  Both already stay native. Bypassing the general container helper on a
  valid index gives a length check and a slot load, keeping the call's
  poll. LLDB reached that length check in `nx_9`. SBCL walks cons cells,
  compares interned symbol identities and reduces an integer accumulator.
  The measured improvement accounts for only part of the gap.
- **Hash lookup:** PC 22 had 589,824 native visits, no VM exits. Half the
  generated keys miss. The candidate calls `bender_table_get` directly
  for a numeric key and retains the prototype walk and miss value. LLDB
  reached that call. Both images still compute the integral remainder
  and probe buckets; specializing dispatch did not halve the lookup cost.
- **Binary trees:** PC 5 constructs the array; PCs 9 and 12 recurse before
  the two child stores. The baseline already executes `nf_3` and
  `nxpr_fold_4`. The experiment only replaces a two-iteration fill with
  two stores of the same boxed value. LLDB reached those stores. Allocation
  order, barriers and GC checks still apply. SBCL builds conses directly.
  The small timing difference overlaps variation in the other Bender arms;
  it is not evidence that initialization dominates allocation.
- **Controls:** fib reaches the two-call scalar recursive helper. The
  executing matrix strip is `nxls_nx_13_32`: at offset 984 the M2 Pro
  multiplies into `d4`, adds that rounded result to `d7`, then stores `d5`.
  Declared SBCL also multiplies and adds separately. Across the five
  candidates fib medians were 3.824–3.878 ms, matrix 4.869–4.948 ms;
  neither control needed a new lowering for this experiment.

Every timed arm matched the independent checksums. VM/native/forced
recovery agreed for all six Bender builds, including signed-zero sort
outputs, distinct and mutable captures, dynamic callees, stack overflow,
table prototypes, string/buffer reads, GC while parked, resume and cancel.
The private evidence archive `690845229-panel-lowering.zip` includes the
executables, generated C, assembly, bytecode, debugger transcripts, site
census, raw samples and replay outputs (SHA-256
`432216913363fef076a90e8bcc3d816c383b4a78f5cc132efd17ba557b4c6ddd`).

The Tak-enabled baseline's generated panel C was byte-identical to the
previous Tak experiment. A follow-up replay with the same compiler parked
at the captured call itself (PC 7 of `invoke`), and inside a recursive
sort with the parent still waiting at PC 37 (child PC 28). All five opt-ins
matched the VM after GC/resume and GC/interrupt/cancel at both points.
These additional recovery cases are included in the current driver.

A clean repeat at `40be09173` used the expanded recovery fixture. All six
timed Bender builds emitted byte-identical C to their counterparts at
`690845229`. The independent eight-block repeat had these medians (ms):

| Batch | Tak-enabled baseline | One change | Faster pairs | SBCL declared |
| --- | ---: | ---: | ---: | ---: |
| Sorting | 15.180 | 4.322 | 8/8 | 6.643 |
| Closures | 30.223 | 17.350 | 8/8 | 2.838 |
| Symbols | 27.465 | 25.003 | 8/8 | 3.926 |
| Hash lookup | 16.889 | 16.367 | 8/8 | 7.645 |
| Binary trees | 26.496 | 25.882 | 7/8 | 4.774 |

Baseline / declared SBCL controls were fib **3.820 / 4.881**, matrix
**4.898 / 4.918**, and Tak **4.300 / 3.113** ms. The clean repeat and its
raw samples are in `40be09173-panel-repeat.zip`. Two additional debugger
stops in `40be09173-recovery-paths.zip` show how the native code restores
the recursive frame chain: the child writes PC 28 on interrupt, then the
parent writes PC 37 while unwinding. The closure helper was also observed
returning the interrupt result to its caller.

At `690845229` the five Linux ARM64 executables each matched the local VM
byte-for-byte, both normally and with forced deoptimization. MinGW x64
compiled all five generated C executors; the Windows VM under Wine passed
the non-scheduler portion of the fixture. Only the macOS ARM64 runs above
were timed against SBCL.

The full Windows VM replay at `40be09173` also passed, including the parked
call, recursive parent, GC, resume and cancellation. Using the Windows CLI
under Wine to emit C and MinGW x64 to link it, all five opt-in builds
produced the VM's stdout in both replay modes. The Windows header disables
the native executor tier: the baseline reports refused light-frame
registrations at startup. These are fallback checks, not Windows native
executor timings or MSVC qualification.

That replay exposed a selection bug: the nil-return opt-in displaced the
existing sort descriptor even on x64, where the recursive executor cannot
enter. The follow-up guard keeps the baseline selection there and when
executor emission is disabled. The corrected Wine build emitted identical
executor C and startup diagnostics to the baseline. On the M2 Pro the
enabled sort still emitted the exact C measured at `40be09173`; its
normal and forced recovery outputs still matched the VM.
