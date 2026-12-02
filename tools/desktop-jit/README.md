# Opt-in desktop JIT (arm64 macOS)

AI-authored first live tier for Bender. From the repository root:

```sh
make desktop-jit
BENDER_JIT=clang build/bender-jit --threshold 2 --calls 5 examples/desktop-jit/polynomial.ben 2 3
```

The example returns `21`. It runs the first two calls in the interpreter,
compiles the **live** function on demand, and selects its executor between
calls in the same VM. Look for `"status":"installed"`, `"first_native_call":3`,
`"entries":3`, `"ops":18`, and `"native_return_exits":3` (JSON whitespace can
vary). Leaving `BENDER_JIT` unset runs the same command in the interpreter.
At exactly the threshold with no more calls, no compiler is started.

For a numeric loop, run:

```sh
BENDER_JIT=clang build/bender-jit --threshold 1 --calls 1024 \
  examples/desktop-jit/reciprocal-squares.ben 1 100001 0
```

This is a **real between-invocation transition**, not loop on-stack replacement.
For this 100,000-term ordered reduction, six paired launches showed:

| Calls | Interpreter whole process | JIT whole process | Interpreter / JIT per post-threshold call |
|---:|---:|---:|---:|
| 2 | 63 ms | 424 ms | 1.440 / 0.332 ms |
| 1,024 | 1,509 ms | **600 ms** | 1.421 / **0.189 ms** |

For the long case the first result was interpreted at ~3.4 ms from host
`main`; first native result ~353 ms. Emitter, compile/link, load/lookup and
verify/install medians were 8.4, 166.4, 172.0 and 0.016 ms respectively.
All **1,023** subsequent calls reached the native return boundary and produced
the reference bits `3ffa519be5fbb345`. All six pairs won end to end in the long
case; none won with two calls. This is one bounded reduction, not the 500-pass
Julia pi-sum benchmark. [Raw times and host hash](../../bench/micro/desktop-jit/live-reduction-panel.json).

A [separate position-balanced three-arm panel](../../bench/micro/desktop-jit/matched-reduction.json)
ran the same 1,024 ordered sums in Julia 1.13.4. Per warm call: Bender VM
**1.420 ms**, Bender JIT **0.188 ms**, Julia **0.090 ms**. Whole launches:
1.509 s, 0.593 s, 0.267 s respectively. Julia reads a volatile upper bound
at each call so the repeated computations cannot collapse to the first one.
Bender uses its normal poll budget and host/fiber call boundary. No Julia
parity claim: the JIT is about 2.1× Julia's warm time on this example.

Use your own file containing one `(fn [x y ...] expression)` and pass one
finite numeric input per parameter. Names are unique lowercase single letters;
the expression accepts binary `+`, `-`, `*`, `/`, numeric comparisons and
`if`. The leaf tier handles short, closed straight-line add/subtract/
multiply leaves. Admitted interpreter expressions outside that tier report
`emitter-refusal`. There is also a bounded reduction form:

```clojure
(fn [a b z] (var s z) (for i a b (+= s (* i i))) s)
```

The body after `+=` can be a scalar expression, not just a sum of squares.
Parameters and locals can be renamed. `a` and `b` are distinct immutable
range parameters (half-open bounds, integral values, `0 ≤ a ≤ b ≤ 1000000`).
The third numeric argument initializes the accumulator. The program may
only update that fresh accumulator, with at most 500 million iterations over
the run (an iteration cap, not an instruction or wall-time cap). The compiler uses the same generic native executor, scalar-strip
proof/guards, original PC exits and 200-credit quantum as AOT. General
programs, imports, heap allocation, recursion, and unbounded loops are not
accepted by this driver. Use ordinary `bender` for
those. Each actual invocation checks its result against the first interpreted
result. `number_bits` preserves the exact numeric value including signed zero.

### How it works

- `build/bender-jit` is an experimental launcher **with** the trusted
  `build/desktop-jit/` sidecar. Keep these together. Building copies the
  corresponding emitter and default runtime headers. The runtime in the host
  is its own executor-enabled amalgamation; the ordinary build has no compiler
  hooks. The platform, config, strict FP and single runtime instance are checked.
- The one owner VM compiles a validated expression to bytecode. After the
  configured number of actual calls it roots the same target, runs the shared
  AOT emitter against its disassembly and sends immutable C over a private
  pipe. The Clang controller has no access to the Bender heap. The host waits
  between calls; there are no outstanding guest frames, worker VMs, asynchronous
  selection, executable patching or mid-invocation OSR in this milestone.
- A private job directory, fixed compiler arguments, input/artifact caps,
  deadline and process-group cleanup bound the compiler request. One artifact
  is eligible per process. After `dlopen`, the host checks a private envelope,
  build layout, runtime identity, original words, full descriptor verifier,
  entry mask and AOT precedence. Only then may it select the descriptor.
  Preinstalled AOT wins. A refused/failed job leaves the function interpreted
  (or in its valid AOT implementation); admitted code remains mapped through
  exit. Normal desktop library validation is not relaxed.
- Reported compile/link, emission, load/lookup, verification, and post-threshold
  invocation times have separate boundaries. `first_result_ms` and
  `first_native_ms` start at host `main`; `process_ms` covers host spawn to
  completion within the Python controller. The performance receipt separately
  clocks the entire public launcher. The threshold is a test control, **not**
  a calibrated profitable threshold. The example's tiny leaf is slower warm
  than the interpreter: [six paired live runs](../../bench/micro/desktop-jit/live-leaf-panel.json).
  Do not extrapolate a JIT gain from successful native entry.

### Checks

`make test-desktop-jit` runs the compiler process-group tests and the actual
live host: exact return boundaries, GC and preinstalled AOT priority, signed
zero/subnormal/overflow results, bad input, cold/off/unsupported modes,
compiler failure, malformed library, missing getter, ABI/word/mask mismatch.
The [bounded-loop replay](../../bench/micro/desktop-jit/reduction-replay/README.md)
compares the dynamically loaded executor to the interpreter through real
quantum parks, including slot bits, original PCs and remaining credits. A
separately instrumented linked arm checks strip retirement and two interrupts
injected at strip boundaries.
The [offline differential probe](../../bench/micro/desktop-jit/README.md)
independently compares the shared emitter to real AOT and replays pi quantum
parks. That offline pi result is not a live JIT benchmark.
