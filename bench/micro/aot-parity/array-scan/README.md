# Numeric array scans in native AOT

On an executor-enabled arm64 macOS build, the ordinary compiler now selects
eligible scans and clipping loops. [Shared-archive results and reproduction](ordinary.md).
For example:

```sh
make -j4 NATIVE_EXECUTORS=1
BENDER_TOOLS="$PWD/tools" build/bender --aot bench/micro/aot-parity/array-scan/example.ben --native -o build/example
build/example  # 3
```

## Historical image-local prototype

AI-authored implementation and measurements under user direction. A single
local rule lowered two scans in the unchanged vendored quicksort and a
separately written feature-threshold loop. In an eight-row historical suite
screen, quicksort went from **2.309 to 1.775 ms** (8/8 paired wins). Julia
took 0.253 ms. The independent threshold benchmark went from **34.5 to
18.75 µs** (6/6). This measures bounded CPU loops, not end-to-end ML, GPU
performance, or C/Rust parity.

**Which mode produced these numbers?** `bender --aot` already builds a
standalone executable; plain AOT embeds bytecode and its VM. The existing
`bender --aot ... --native` also emits native code for eligible operations.
The scan experiment adds one *extra* offline lowering via `build_image.py`.
“Stock” is native AOT without that lowering; “on” is native AOT with it.
Neither arm uses the desktop JIT. At the time of this experiment `--native`
alone did not turn on the scan pass.

## Use it on another program

From a native-executor Make checkout on arm64 macOS with Apple Clang:

```sh
make -j4 NATIVE_EXECUTORS=1 HAS_SHARED=0
dir=bench/micro/aot-parity/array-scan
python3 -IB "$dir/build_image.py" "$dir/example.ben" build/scan-example --audit
build/scan-example/app
```

The [example](example.ben) uses normal Bender: it returns `3` for the first
feature above its noise floor. Its diagnostic binary reported four reads and
three completed backedges. Pass your own source instead. `--explain-only`
writes the plan without building an executable. Without `--audit` the loop
counters are compiled out. Build output directories must be new. The
resulting program needs no compiler to execute.

`explain.json` identifies function, starting bytecode PC, operand slots, and
direction. It distinguishes compile-time facts from live guards. The optional
`scan-site` stderr rows are **observations**: body ID, completed reads, completed
backedges, out-of-bounds refusals, nonnumeric/special comparison exits, parks
at reads, parks at backedges. They aren't times. Sites with identical five
words share one body and counts; an independently loaded matching word window
can use that same body. There is no claim to count every early guard refusal.

## What is compiled

`sites.ben` asks the regular whole-program compiler for decoded instructions
and their words. `compile.py` looks for an indexed one-argument read, ordered
comparison with a loop-invariant slot, conditional exit, unit step of the
index, and backward jump. It checks operand relationships and distinctness,
both jump targets and the existence of a successor. It uses neither the
function name nor a stored benchmark fingerprint. It then emits C for those
actual slots and operations, and binds it by comparing **live** words.

`scan.inc` keeps the pivot and index as C scalars; the user’s array retains
its ordinary boxed, mutable layout. Each element is checked. An unsupported
receiver or index falls back before the read poll; a nonnumeric value *read
successfully* resumes at the comparison, after that one poll. Both original
polls still occur. The exposed VM frame slots and PC are current on an
interrupt. No backing pointer survives a park, collection or publication
handoff. Array writes, recursion, arbitrary-entry PCs and dynamic comparisons
retain their existing implementations.

The driver builds an **image-local runtime**: a checked transformation of a
disposable amalgamation hooks VM-only fused reads, and a second hook at existing
native labels reaches the same generated bodies. The global verifier and the
canonical benchmark aren't modified. This is an offline experimental backend,
not a new `bender --aot` default or a desktop-JIT feature. Packaging the plan
without recompiling a runtime per image is still open.

## Evidence and tradeoffs

- [Independent diagnostic receipt](diagnostic.json): identical source image;
  stock AOT, hook-disabled, and hook-enabled executables. Off and on link the
  same runtime object. Six balanced process orders; first two calls discarded,
  ten measured per process. The full sort **including seed/allocation/fill**
  took 2.272 → 1.715 ms (6/6 vs stock). Each VM/AOT vector matched all 40,000
  bytes for both the seeded and duplicate sort fixtures.
- A separate no-registration VM oracle checked 90 cases at inherited budgets
  2–11. Both other audit arms and an ASan/UBSan build matched the trace:
  1,549 parked snapshots, including frame chain, slot values, remaining
  credits, array contents and error outcomes. Cases include a missing
  sentinel, mixed/special values, array growth and a forced collection while
  parked. A queued peer saw the worker at its original jump PC 5, changed the
  array, and the worker returned the new index 300. ASan printed the existing
  fiber stack-switch `__asan_handle_no_return` warning.
- [Cumulative screen](suite.json): eight balanced blocks of the published
  amortized-matrix + Mandelbrot + Fibonacci stock arm, off, on, and Julia.
  The two new links reuse the exact sealed image, modules, and shared object.
  Fresh checks matched all eight Bender oracle answers, all print bytes,
  Mandelbrot, Fibonacci, both complete sort vectors and the full DGEMM dump.
  Other warm median paired on/stock ratios were 0.994–1.011. Whole-process
  medians were 471.2 ms stock and 469.4 ms on. These are historical suite
  workloads; they do not satisfy the all-eight parity gate.
- **The hooks have a cost.** In the cumulative screen the disabled-hook link
  took 2.480 ms on quicksort versus 2.309 ms stock. The useful comparison is
  **on versus stock**, not only on versus off. The scoped diagnostic on binary
  added 424 bytes, took about 5.1 ms to launch/load/exit without work, and
  required 8.4 s to compile its image-specific runtime, separate from emission
  and linking. The stock toolchain is unaffected by the experiment.

Next: try the same compiler data flow on a bounded read/compare/write loop,
and measure whether a sealed-image lookup can remove the per-call hook cost
and per-image runtime compilation. Keep the existing whole-output, park/peer
and stock-binary comparisons before considering a production switch.

## Reproduce the experiment

```sh
python3 -IB "$dir/test_plan.py"
python3 -IB "$dir/run.py" build/scan-proof --runtime "$PWD" --sanitize
make -B -j4 NATIVE_EXECUTORS=1 HAS_SHARED=0 >build/scan-runtime.log 2>&1
python3 -B bench/micro/aot-parity/panel.py build/scan-smoke --runtime "$PWD" \
  --runtime-build-log build/scan-runtime.log --julia julia --direct-print \
  --normal-prep bench/micro/aot-parity/normal.py --matrix-calls --mandel-register \
  --fib-frame --cycles 2 --smoke
python3 -IB "$dir/suite_screen.py" build/scan-smoke build/scan-suite
```
