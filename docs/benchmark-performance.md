# Measuring the Stage 1 compiler

The [timing tables](benchmarks.md) compare programs. To find out why a
program ran at a given speed, follow a single operation through the
[compiler](architecture.md), inspect the generated code and count how
often the program actually uses it.

For the production timing change, see the [initial regression](#what-changed-in-production),
[Stage 1 improvements](#guarded-updates-and-array-fills) and
[remaining costs](#where-application-time-goes). The separate
[FASTA study](#what-ran-in-fasta) follows two implementations through
the same compiler.

The initial SSA and ARM64 diagnostics used the same `688345da3` driver as the
[earlier process measurements](benchmark-legacy.md#earlier-process-measurements-at-688345da3)
on macOS ARM64. Both AI-run diagnostics used experimental switches.
The [measurements and settings](../bench/results/stage1-688345da3/analysis.json)
include input hashes, per-application counts, the two ARM64 code summaries
and the execution counters. Neither diagnostic measured elapsed time.

## What the linker experiment tested

The [ordinary ARM64 comparison](benchmark-legacy.md#arm64-code-generation)
keeps the host toolchain fixed. A separate AI-run experiment at
`9b0f2b94d` investigated whether [libtcc could build the executable](building.md#experimental-libtcc-builds)
without launching an optimizing compiler. It changed compiler support,
target adapters and some runtime packaging along with the linker.
It cannot isolate a speed difference between linkers.

On an Apple M2 Pro, the experiment timed 18 balanced rounds of the
same three loop batches with JIT and PGO disabled. Times below are
median milliseconds inside the process. The VM row runs bytecode in
a libtcc-built launcher. In the direct rows, Bender generated the loop
instructions and libtcc compiled the surrounding C and linked the file.

| macOS ARM64 prototype | Reduction | Midpoint | Swap |
|---|---:|---:|---:|
| VM | 92.87 | 404.94 | 105.54 |
| Generated C compiled by TinyCC | 356.85 | 1,939.96 | 362.82 |
| Generated C with two scalar strips enabled | 63.28 | 188.70 | 358.27 |
| Direct ARM64 | 51.55 | 78.87 | 48.69 |
| Direct ARM64 with five experimental switches | 26.56 | 31.15 | 26.45 |
| C reference compiled by TinyCC | 66.81 | 67.24 | 64.26 |
| Declared SBCL 2.6.11 | 16.00 | 21.24 | 15.78 |

The portable C path skipped GCC/Clang-specific loop optimizations.
An adapted build admitted the reduction and midpoint scalar strips,
using a volatile divisor barrier. Swap had no corresponding strip.
This explains why changing the C compiler can change both the selected
code and its speed. The five switches are listed in the
[loop comparison](benchmark-legacy.md#arm64-code-generation).

Separate macOS and Linux probes recorded 576 successful returns per
direct body (64 warm-up and 512 measured calls in the corresponding
timing run). A scheduling test at `20000 64` interrupted each body
128 times. Execution resumed with the VM's checksums. Forcing
deoptimization prevented all direct entries. These are targeted
checks; other floating-point modes, thread-local state and general
application coverage remain open.

The nine Benchmarks Game programs and buffered FASTA matched their
small and large reference outputs on both hosts in both build modes.
Spectral norm required a longer timeout. Only Mandelbrot emitted an
ARM64 body; instrumented runs observed no calls to it at either size.
Those applications therefore give evidence about C and VM fallback.
Keep this prototype separate from the [production application
ratios](benchmark-legacy.md#production-wpo-and-c).

## What the compiler could analyze

The [semantic coverage runner](../bench/wpo_semantic_coverage.py) compiled
the nine Benchmarks Game entries and five more applications: an LRU cache,
a coroutine sieve, JSON serialization, N-body and spectral norm. It
examined the compiler's early static single assignment (SSA) representation,
where every computed value has one definition.

| Question | Result across 14 entries |
| --- | ---: |
| How many definitions passed the SSA verifier? | 86 |
| How many did the compiler decline to capture? | 2 |
| How many did the verifier reject? | 0 |
| How many verified SSA rows did the planner examine? | 6,422 |
| How many rows kept the general boxed representation? | 6,421 |
| How many dispatch sites stayed generic? | 602 |
| How many used a known target with boxed values? | 68 |
| How many machine frames did this configuration emit? | 0 |

The compiler declined one definition each in FASTA and JSON because of
mutable captured state. The verifier checks the structure of captured
definitions. Passing that check says nothing about the cost of a call.
A known function can still receive tagged Bender values and return one.
Keeping a value in a machine register across that call requires agreement
on its representation, the effects of the call and how execution resumes
if a guard fails.

These counts apply to the early SSA pipeline with the local and loop
number experiments off. The ordinary [bytecode optimizers](architecture.md#how-bytecode-patterns-become-c)
can independently generate native code for the same source. Dividing the
number of boxed rows by total rows would give a misleading estimate of
time spent in the interpreter. One frequently executed loop can dominate
thousands of cold instructions.

## What ran in the linked executable

The [ARM64 experiment](../bench/wpo_machine_captures.py) isolates
`mandel-iter`, a helper that uses captured numbers in Mandelbrot. Two
builds change how values move between blocks in the generated function.
The harness checks the emitted leaf, disassembles the linked program and
verifies the call target. Separate instrumented binaries count executions.

| Per generated function | Edge optimization off | On |
| --- | ---: | ---: |
| Static instructions | 146 | 137 |
| Stack frame, bytes | 16 | 0 |
| Stack loads / stores | 2 / 2 | 0 / 0 |
| Arithmetic guards | 2 | 2 |

| Image width | Normal hits, each build | Forced fallback | Existing helper enabled |
| ---: | ---: | ---: | ---: |
| 200 | 40,000 | 0 | 0 |
| 1600 | 2,560,000 | 0 | 0 |

Both sizes produced the expected output in every configuration.
With the other helper disabled, the instrumented machine path ran
once per pixel. Re-enabling the helper reduced the count to zero, as
did forcing fallback. The smaller function therefore cannot explain
the ordinary production result by itself. A speed claim would require
a timed comparison with the same helper policy and no instrumentation.

## What changed in production

[Nine programs, both controls and all samples](../bench/results/wpo-revisions-3ec1a423f.json) ·
[AI-authored runner](../bench/wpo_revision_pair.py)

The guarded-call compiler at `c18ee622a` selected a complete permutation
loop by default. After a [checksum error](benchmark-legacy.md#permutation-experiment)
surfaced, the matcher was corrected and the fixed template became opt-in.
`3ec1a423f` uses ordinary generated code on this input. The two compilers
also differ in other respects, including the native tree guards.

The AI-run comparison used the same Apple M2 Pro and Apple Clang 21, the
[nine standard inputs](benchmark-legacy.md#production-wpo-and-c) and one
C binary per program. Both checkouts built with
`--production --no-jit --no-pgo --no-incremental`. After one warm-up, each
of the six possible orders ran once. Every launch had to match the pinned
output. Small inputs were also checked with forced fallback. Times are
median milliseconds including process startup. A positive change is slower.
Wins count blocks where the later compiler finished first among the two
Bender builds. The one-minute load average ranged from 4.65 to 6.70.

| Program | c18ee622a | 3ec1a423f | C | Change | Wins | Later / C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| fasta | 804.492 | 815.657 | 85.208 | +1.4% | 2/6 | 9.572× |
| binary-trees | 174.801 | 179.919 | 244.353 | +2.9% | 1/6 | 0.736× |
| mandelbrot | 188.699 | 188.152 | 173.961 | -0.3% | 2/6 | 1.082× |
| revcomp | 142.522 | 142.865 | 144.085 | +0.2% | 3/6 | 0.992× |
| k-nucleotide | 1953.071 | 1939.976 | 218.221 | -0.7% | 3/6 | 8.890× |
| regex-redux | 1128.808 | 1124.877 | 1406.188 | -0.3% | 4/6 | 0.800× |
| nbody | 259.407 | 259.067 | 248.065 | -0.1% | 4/6 | 1.044× |
| spectralnorm | 1225.450 | 1226.256 | 1167.877 | +0.1% | 2/6 | 1.050× |
| fannkuch | 167.542 | 636.562 | 175.500 | +279.9% | 0/6 | 3.627× |

Fannkuch accounts for nearly the entire 16.4% increase in elapsed time.
Excluding it from both sides leaves a 0.4% increase. Six programs emitted byte-identical native C.
The exceptions were binary trees, N-body and Fannkuch. Small differences
under load need another run before drawing conclusions.

Restricting this run to Mandelbrot, spectral norm, Fannkuch, binary
trees and N-body gives **0.959× C to 1.259× C**. These are the same
five programs as the [seven-runtime comparison](benchmark-legacy.md#seven-runtime-comparison).
The latter uses a different build command, timing schedule and calculation.
Comparing the five-program result directly with the nine-program result
would also conflate the compiler change with the cost of text processing.

An earlier AI-run five-program result of **1.043× C** used the
lower-level native AOT harness. Its saved version string and manifest
identified `046dd50ed`, but the driver digest differed from the baseline
with that version. All five generated C files matched the retained
`c18ee622a` production capture, including the permutation executor. The
rebuild above uses recorded source revisions and compiler hashes. The
older result is excluded from the published aggregates.

### Separate controls at 3ec1a423f

Each control used a fresh warm-up and six alternating pairs. These
measurements are excluded from the nine-program results.

| Program and option | Default, ms | Enabled, ms | Change | Wins |
| --- | ---: | ---: | ---: | ---: |
| fannkuch, permutation template | 642.034 | 165.157 | -74.3% | 6/6 |
| k-nucleotide, table hit and reuse | 1963.276 | 1352.691 | -31.1% | 6/6 |

`BENDER_WPO_I32_PERMUTATION=1` restored the previous speed on the
canonical program with the stricter matcher. It still selects a specific
prewritten C loop. The general compiler challenge is to keep array values
unboxed across calls and reconstruct visible state on an interruption.

The second control used **both** `BENDER_WPO_TABLE_HIT=1` and
`BENDER_WPO_TABLE_REUSE=1`. The generated code contained two guarded
update sites. The pair alone cannot tell how much each switch contributed.

### Guarded updates and array fills

[Samples and generated code hashes](../bench/results/wpo-revisions-4c22f9112.json) ·
[Reproduction instructions](../bench/results/stage1-688345da3/README.md#compare-the-three-compiler-revisions)

This second AI-run comparison rebuilt each program with `3ec1a423f` and
`4c22f9112`. It used the same compiler settings, inputs, output checks
and six orders as above. It also checked both forced-fallback builds
and the later VM on small and performance inputs. Load ranged from
4.37 to 6.35 across measured blocks. Times are median milliseconds.

| Program | 3ec1a423f | 4c22f9112 | C | Change | Wins | Later / C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| fasta | 784.765 | 785.977 | 82.389 | +0.2% | 4/6 | 9.540× |
| binary-trees | 167.260 | 166.195 | 236.704 | -0.6% | 4/6 | 0.702× |
| mandelbrot | 182.053 | 182.647 | 167.285 | +0.3% | 1/6 | 1.092× |
| revcomp | 137.034 | 138.846 | 141.709 | +1.3% | 1/6 | 0.980× |
| k-nucleotide | 1846.759 | 1242.369 | 208.323 | -32.7% | 6/6 | 5.964× |
| regex-redux | 1089.247 | 1086.187 | 1358.824 | -0.3% | 5/6 | 0.799× |
| nbody | 250.725 | 250.908 | 240.327 | +0.1% | 3/6 | 1.044× |
| spectralnorm | 1188.578 | 1191.998 | 1134.400 | +0.3% | 2/6 | 1.051× |
| fannkuch | 619.835 | 379.643 | 169.425 | -38.8% | 6/6 | 2.241× |

Only two programs changed their generated C. K-nucleotide contained
two guarded numeric updates and no standalone bucket reuse. Fannkuch
contained one checked complete array fill and no fixed permutation
executor. The helper copies the entire input before reversing prefixes.
The compiler translates those operations and leaves the outer checksum
in the caller. A [regression test](../test/suite-wpo-call-abi.ben)
changes the starting checksum to 7 and requires the full overwrite to
remain available while the fixed template declines the changed caller.

The [production controls](architecture.md#what-each-wpo-pass-needs)
are `BENDER_WPO_TABLE_HIT=0` and `BENDER_WPO_I32_WRITERS=0` to disable
each path individually. Both improvements won six pairs. Seven programs
emitted byte-identical C, so the small fluctuations elsewhere give no
evidence of a code generation change.

### Did the generated code run?

The [untimed probes](../bench/results/stage1-4c22f9112/probes.json)
counted completed updates in separate instrumented builds. The generated
native C matched the timed `4c22f9112` files exactly. Disabling just the
integer writer for Fannkuch or just table hits for K-nucleotide restored
the corresponding `3ec1a423f` file byte for byte. Both sizes also returned
the pinned output with each path disabled and with forced fallback.

| Program | Small | Small forced | Performance | Performance forced |
| --- | ---: | ---: | ---: | ---: |
| fannkuch | 5,040 | 0 | 3,628,791 | 0 |
| k-nucleotide | 21,991 | 0 | 13,717,516 | 0 |

Fannkuch calls the integer helper once per permutation. An
[independent enumeration](../bench/wpo_revision_probes.py) counts one
loop backedge per copied element, one per flip and one per swap inside
the flip. At size 7 the maximum is 51. At size 10 it is 138, and exactly
nine of 3,628,800 permutations exceed the helper's 128-backedge limit.
That accounts for all nine missing completions. K-nucleotide adds the
counts from both existing-key update sites.

### Matched results by program set

Each pair uses its own C reference. The middle revision was timed twice.
The change column compares the geometric means within that session.

| Stage 1 revisions | Program set | Earlier / C | Later / C | Change |
| --- | --- | ---: | ---: | ---: |
| c18ee622a → 3ec1a423f | All nine | 1.559× | 1.815× | +16.4% |
| c18ee622a → 3ec1a423f | Without Fannkuch | 1.658× | 1.665× | +0.4% |
| c18ee622a → 3ec1a423f | Five compute programs | 0.959× | 1.259× | +31.3% |
| 3ec1a423f → 4c22f9112 | All nine | 1.803× | 1.636× | -9.3% |
| 3ec1a423f → 4c22f9112 | Without Fannkuch | 1.650× | 1.573× | -4.7% |
| 3ec1a423f → 4c22f9112 | Five compute programs | 1.252× | 1.135× | -9.3% |

Among the three time targets for this host, N-body at 5 million steps
was below 400 ms. Fannkuch at 10 was above 250 ms, and K-nucleotide at
FASTA 400000 was above 600 ms. Only ordinary production runs count here.

## Where application time goes

**Use Stage 1 for these workloads.** [Stage 2](compiler.md#how-bender-compiles-part-of-its-own-optimizer)
can run the compiler's `intersect-indexed` analysis in native code.
Its benefit would be shorter builds. It adds no application optimization.
All the application comparisons here use Stage 1.

### Following one loop from bytecode to ARM64

Does the bytecode compute the wrong answer, or does native code do extra work
to get the right answer? The [affine loop](../test/fixtures/wpo-affine-step.ben)
separates those questions. Its body is `value = value * y + z`. There are no
type declarations in the Bender source. The SBCL reference declares double
floats and requests safety 3 and float accuracy 3.

| Layer | What the AI-run check observed on Apple ARM64 |
| --- | --- |
| Bender bytecode | PC 4: `mul 7 5 1`; PC 5: `add 5 7 2`. Slot 7 carries the rounded product into the add. |
| Generated C | Two `double` assignments in the native loop, with floating-point contraction disabled. The loop checks the incoming value types before using their unboxed representations. |
| Linked Bender loop | `fmul d13, d10, d9` then `fadd d10, d13, d11`. The carried value stays in `d10`. The ordinary AOT and production WPO loop disassemblies were identical on this build. Bender also checks the iteration budget and saves VM slots at chunk boundaries. |
| SBCL 2.6.11 | `FMUL D1, D1, D2` then `FADD D1, D1, D3`. The carried value stays in `D1`. The function boxes its final result after leaving the loop. |

Nine cases checked all 64 output bits across the VM, ordinary AOT, production
WPO, a build with the native loop disabled, and SBCL. For example,
`(1 + 2⁻²⁷) × (1 − 2⁻²⁷) − 1` must return positive zero: the multiply rounds
before the subtraction. A fused operation returns `−2⁻⁵⁴`. Other cases cover
signed zero, a subnormal and trips on both sides of the 128-iteration boundary.
A separate instrumented build recorded a native loop exit with 129 numeric
iterations and a refusal with an unused nonnumeric multiplier on a zero-trip
call. Both returned the expected bits.

On the same M2 Pro, an AI-run diagnostic at `4c22f9112` ran 32 million
iterations per fresh process. The [recorded medians](../bench/results/wpo-affine-4c22f9112.json)
were **79.65 ms** for ordinary AOT, **80.03 ms** for production,
**170.02 ms** with the native loop disabled, and **87.26 ms** for the SBCL
executable. One warm-up was discarded and all eight measured blocks were
retained. Times include startup. The control still emitted `fmul` and `fadd`;
it also spent time checking operands, moving values through VM slots and
polling. A mnemonic count alone misses that cost.

To reproduce on macOS ARM64 with Clang, SBCL and Python 3.10+, run these
commands from a clean checkout. Use a new output directory:

```sh
make clean
make -j6 CC=clang NATIVE_EXECUTORS=1 all build/bender.h
build/bender -v
out=$(mktemp -d)/affine
make NATIVE_EXECUTORS=1 test-affine-lowering ARGS="--out $out"
python3 -B bench/time_affine_lowering.py --out "$out"
```

`bytecode.txt`, `app-native/native.c`, `app.asm`, `plain.asm`, `sbcl.asm`,
the probe logs, `outputs.txt` and `times.json` let you inspect each step.
To inspect a previously built compiler, run `python3 -B bench/check_affine_lowering.py`
with `--root /path/to/its/checkout --out "$out"` from the reporting checkout.
This check covers one native loop. The [older reduction study](internals/bender-sbcl-comparative-study.md#actual-for-loop-continuing-path)
found a boxed Bender path that repeatedly checked the same values. That is
why it matters to identify which path an application actually executes.

### What ran in FASTA

At Pankaj Doharey's suggestion, we checked whether the programs did
equivalent work before comparing the compilers. The AI-run
[source comparison](benchmark-legacy.md#fasta-source-comparison) at `93369de99`
found that the original Bender algorithm was correct. The implementation
made two helper calls per draw and converted each line to a string.
Changing the source cut generated-C time by **64.4%**. The buffered
version still took **2.67×** the time of optimized SBCL and **3.39×**
the time of Clang.

The [original](../bench/benchmarksgame/fasta.ben) stages about 64 KiB of
output at a time. The [variant](../bench/benchmarksgame/variants/fasta-buffered.ben)
follows the [optimized SBCL writer](../bench/benchmarksgame/sbcl-best/fasta.lisp):
inline the draw and search, keep the seed local, store cumulative
thresholds in a double array and fill one output buffer. That buffer
grows with N and must fit a signed 32-bit length. The
[C port](../bench/benchmarksgame/ports/c/fasta.c) keeps a line buffer.
These changes were measured together. The experiment cannot isolate
the savings from each change.

| Bender mode, median ms | Original | Buffered | Time saved | Buffered wins |
|---|---:|---:|---:|---:|
| VM | 1,042.703 | 546.744 | 47.6% | 10/10 |
| Production via C | 824.438 | 293.202 | 64.4% | 10/10 |
| Production direct, C fallback | 815.099 | 293.543 | 64.0% | 10/10 |

All implementations repeat the 287-byte fragment for 2N bases, then
generate 3N and 5N bases from two distributions. They start at seed 42,
carry the seed across records, select the first cumulative threshold
strictly above the draw and wrap at 60 columns. At N=700,000 the seed
after record TWO is 99,786 and the final seed is 136,618. All 160
preflight outputs matched the [independent oracle](../bench/benchmarksgame/game_fasta_reference.py)
at 16 sizes. All 100 timed processes and ten warm-ups produced the same
7,116,745 bytes at the measurement size.

#### Calls, guards and actual instructions

Separate instrumented C builds recorded the following work at N=700,000.
The counts describe runtime events and bytecode operations. A single
executor entry can run millions of iterations.

| Counter | Original | Buffered |
|---|---:|---:|
| Chained native calls | 11,200,000 | 0 |
| Native executor entries | 16,893,937 | 7 |
| Interpreted dispatches | 2,546,612 | 174 |
| Bytecode words retired by native executors | 342,460,574 | 253,096,659 |

In the original, `emit-random` calls `select-char`, which calls
`gen-random`. The buffered `write-random` contains all three operations
in 50 bytecode words. Compare its program counters (PCs) with the
inlined loop in `FASTA-WRITE-RANDOM` and Clang's `randomseq`:

| Buffered PCs | Clang ARM64 | Optimized SBCL ARM64 | Bender via C, linked ARM64 |
|---|---|---|---|
| 7–12: update seed and take remainder | `madd`, `umull`, `lsr #46`, `msub` | `mul`, `add`, `umulh`, `lsr`, `msub` | `fmul`, `fadd`, checked conversion, `sdiv`, `msub` |
| 13–14: scale draw | `ucvtf`, `fdiv` | `ucvtf`, `fdiv` | `fdiv` |
| 16–23: scan thresholds | Indexed load and `fcmp` | Indexed load and `fcmpe` | Call a C loop helper; check and convert the numeric index before loading |
| 24–41: choose byte, store and wrap | Byte load and store | Guarded byte store | Checked string lookup and buffer write, column update and backedge poll |

The direct build reported:

```text
loop-strip write-random 16..23 admitted
loop-strip write-random 5..41 refused typed-nest
wpo-machine-refused 3 write-random unsupported-opcode
```

The [C loop planner](../tools/native-loop-strip-plan.ben) accepted the
inner search and declined the outer loop containing a nested double-array
read. The separate machine planner declined the writer. Both FASTA sources
produced **zero direct ARM64 bodies**. The C and direct builds had
identical linked instructions for the buffered writer and its search
helpers. At N=1, LLDB recorded eight hits each at `fmul`, `sdiv`, `fdiv`
and the generic search entry in each executable. This verifies the
executed path on a small input; the larger run supplied the work counts.

The [integer specialization](../tools/native-loop-strip.ben) checked the
draw as well as the index. A draw lies in `[0, 1)`, where only zero is
integral. In each source, just **40 of 5,600,000** searches entered the
integer version. The remaining 5,599,960 took the generic path. In a
private copy of the buffered generated C, starting directly on the generic
path reduced the median from 293.202 to **287.169 ms** (2.06%, 10/10
pairs). This diagnostic edit accounts for about 6 ms of the gap and is
excluded from the compiler rankings.

#### Why the remainder and division need different proofs

For an integer seed from 0 through 139,967, `x = 3877*seed + 29573` is
at most 542,681,632. Clang used the following exact unsigned quotient
and remainder sequence, checked against the VM for all 139,968 seeds:

```c
uint32_t x = seed * 3877u + 29573u;
uint32_t q = ((uint64_t)x * 502748801u) >> 46;
seed = x - q * 139968u;
```

The product fits 64 bits. The multiplier times 139,968 equals `2^46 + 704`.
Since `704*x < 2^46`, the quotient estimate exceeds the exact ratio by
less than `1/139968`. It cannot cross the next integer. Applying this
rewrite requires proof of the range and divisor. The original uses a live
capture; the buffered writer loads a literal from the constant pool.
Even a known integer remainder leaves the subsequent binary64 division
in place. In general, replacing division by multiplication by a rounded
reciprocal can change the answer: `257 / 65534` and `257 * (1 / 65534)`
differ by one binary64 step.

#### Reproduce the comparison

Use a clean checkout on Apple Silicon with Apple Clang, Python 3.10+,
SBCL and permission to debug local processes with LLDB. Choose a new
output directory outside the checkout. The runner checks the compiler
revision and expects the instruction patterns at `93369de99`.

```sh
make clean
export CC=clang NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1
make -j6 all build/bender.h
build/bender -v
make test-game-fasta GAME_FASTA_AOT_FLAGS=--native
make bench-bytecode-fasta ARGS="--out $HOME/bender-fasta"
```

The [runner](../bench/bytecode-coverage/fasta.py) saves `results.json`,
`clang.log`, `sbcl.log`, `sbcl-best.log` and a directory per Bender source.
Start with `buffered/bytecode.tsv`, `buffered/direct-build.stderr`,
`buffered/c-linked.log`, `buffered/direct-hits.log` and
`buffered/telemetry/profile.stderr`. Timing excludes the debugger,
instrumentation and output hashing.

### Compiler experiments and proposed work

The [current architecture](architecture.md#how-an-application-reaches-machine-code)
shares some analyses between machine C and ARM64. Ordinary generated
C loops and the runtime JIT still have separate admission rules.
The following priorities are proposals. The goal is to reuse verified
facts across backends and measure each change independently.

| Priority | Proposed work | Required evidence |
|---|---|---|
| P0 | Track the integer search index independently of the fractional draw. Carry exact seed and counter representations through the outer loop. | Count guard failures, conversions and loads. Check negative zero, overflow, aliases and mutations of live captures. |
| P0 | Admit more nested typed-vector loops and share range, branch and copy proofs. | Reconstruct every live slot at each original poll. Verify that interrupted writes occur exactly once. |
| P1 | Lower proven constant remainders, hoist invariants and remove redundant bounds checks. | Preserve zero-trip effects, binary64 rounding and floating-point status. Inspect the executed loop and time it against the same source. |
| P1 | Extend direct instruction coverage and escape analysis. | Verify object entry, GC roots, object identity and recovery. Compare K-nucleotide and Fannkuch source work before attributing their gaps to code generation. |
| P2 | Explore cost-guided equality saturation, affine loop transformations and an independent x86-64 application object emitter. | Require separate platform, correctness and performance checks for each change. |

Existing [machine experiments](../bench/aot-loops/README.md#experimental-direct-arm64-optimizations)
cover selected ranges, comparison results and register copies. The
generated-C switches `BENDER_WPO_NONNEGATIVE_RANGES` and
`BENDER_WPO_UNSIGNED_REM` target eligible loops and remain opt-in.
Production now requests `BENDER_WPO_STATE_U32` and the guarded capture
and call passes. Lexical initializers supply candidates for constant
remainder divisors. The live bits must match. Eligible callers can stage
indexed reads and byte appends with the captured store. The historical
FASTA source comparison above keeps `STATE_U32` off. For a new comparison
of the production profile and its controls, see the
[call and array measurements](../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions).
Retained integer arrays remain opt-in. AI-authored by OpenAI GPT-6.3 Astra.

### Costs by workload

| Workload | What the implementation already does | What to measure next |
| --- | --- | --- |
| Tak, Takr, Takl and CPSTAK | [Resumable self-calls and an experimental ARM64 calling convention](architecture.md#calls-and-recovery) cover some recursive functions. The [Takr experiment](benchmark-archive.md#stage-1-mutual-recursion) passed scalar arguments directly. | Count remaining boxed calls, closure and pair allocations, and exits that reconstruct a frame. Test interruption and dynamic call targets before widening eligibility. |
| Fannkuch and Merkle trees | A checked array fill can stage integer cells. Tree construction and identity have different constraints. | Measure values boxed across the outer loop, heap allocation and collection time. Elide objects only when identity and escape checks permit it. |
| FASTA and K-nucleotide | The [buffered FASTA variant](#what-ran-in-fasta) removes per-draw calls. K-nucleotide creates string keys and updates counts. | Measure seed arithmetic separately from search and output. Separate key construction from lookup and update. |
| LRU, JSON and integer-heavy loops | The [LRU analysis](benchmark-archive.md#diagnostic-results-on-apple-arm64) isolates key generation, indexing and node reuse. The JSON port parses and formats text and preserves key order. | Profile numeric keys and node updates separately from string-key hits. Check equivalent output work, including where serialization is digested. Verify fixed-width arithmetic at boundaries. |
| Coroutine sieve | The [fiber implementation](../bench/micro/extended/coro-prime-sieve/bender/coro-prime-sieve.ben) uses `resume` and `yield`. Prebuilding the chain left most of the [measured cost](benchmark-archive.md#diagnostic-results-on-apple-arm64) intact. | Separate resume, yield and filter dispatch from fiber construction. A general direct call cannot discard a suspended continuation. |

### Fibers and routed actors

The [million-hop comparison](../bench/results/wave-refresh-ccdb102e0/README.md)
at `ccdb102e0` distinguishes VM-local fibers from routed actors. Each
median below comes from five successful launches in the [original CSV](../bench/results/wave-refresh-ccdb102e0/milliseconds.csv).
Setup includes the communication structures. Handoff passes one value down
the chain. These historical times describe serial latency; the phase
medians need not add to the median total.

| Mode | Setup, ms | Handoff, ms | In-process total, ms |
| --- | ---: | ---: | ---: |
| Bender fibers, native AOT | 1,348 | 709 | 2,113 |
| Bender fibers, JIT off | 1,617 | 726 | 2,344 |
| Bender actors, 11 worker lanes requested | 5,302 | 1,129 | 6,629 |
| Go, GOMAXPROCS=1 | 1,463 | 879 | 2,343 |
| Erlang, one scheduler | 1,477 | 1,466 | 2,952 |
| Rust, current-thread Tokio | 214 | 475 | 690 |

Use the same scheduler settings and timing window on both sides when
assessing changes to stacks, garbage collection or scheduling.

## Interpreting the timing panels

- **Look at the largest gaps first.** In the matched `4c22f9112` run,
  FASTA took 786 ms against 82 ms for C. K-nucleotide took 1,242 ms
  against 208 ms. Check how often the generated code crosses a boxed
  call boundary, allocates strings or updates a table before attributing
  either gap to a specific optimization. The [older table experiments](benchmark-archive.md#guarded-updates-on-existing-string-keys)
  give examples of useful counters.
- **Separate build policy from workload choice.** The nine-program run
  includes text generation, parsing and string operations. The five-program
  comparisons omit these. Use the per-program times before drawing a
  conclusion about CPU-bound code or an application that processes text.
- **Compare like inputs.** The warm SBCL panel measures repeated calls.
  Its binary-trees kernel uses different input sizes, repetitions and
  allocation patterns from the standalone program. Even identical
  output bytes can result from different amounts of work.
- **Isolate a change.** The [permutation experiment](benchmark-legacy.md#permutation-experiment)
  compares the same production build settings with one additional
  recognizer. Its result applies to a narrow bytecode pattern. The
  checksum regression tests why constants and control flow matter.
- **Retain failed assumptions.** A successful native run, a VM run and
  a forced fallback can agree on valid inputs while differing on an
  empty array or an aliased write. Test those cases before accepting
  a new optimization. [Spec replay](clj-spec.md#compare-a-contract-across-vm-aot-and-wpo)
  can exercise the same contracts in all three modes.

## Reproduce the diagnostics

Use the [pinned checkout and build instructions](../bench/results/stage1-688345da3/README.md)
first. On macOS ARM64 with Apple Clang and `objdump` or `llvm-objdump`, create a new output
directory outside the repository:

```sh
out=$(mktemp -d)
python3 -B bench/wpo_semantic_coverage.py --out "$out/base"
python3 -B bench/wpo_machine_captures.py --arm64-edges --verify-only --out "$out/edges"
python3 -B bench/wpo_machine_capture_report.py --arm64-edges --verify-only \
  --verify "$out/edges" --compiler build/bender
```

The verifier reports zero timed launches in this mode. Keep the original
directory for independent verification of the binaries and disassembly.
The downloadable summary omits those artifacts and local paths.
For prior experiments and the earlier cross-language catalog, see the
[benchmark archive](benchmark-archive.md) and [December 28 assessment](benchmark-history.md).
