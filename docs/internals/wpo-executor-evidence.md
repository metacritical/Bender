# Which WPO optimizations reach native code?

AI-authored investigation under user direction, 28 December 2026. This
implements the first diagnostic step in the [performance handoff](wpo-performance-handoff.md).
The question is whether the optimizer changes the function doing the work.
Compare three observations separately:

1. **Eligibility.** Which proof succeeds or fails on the original definition?
2. **Emission.** Which executor and helpers reach the native translation unit?
3. **Execution.** Which operations execute there and which return to the VM?

## Reproduce the paired diagnostic

Use a clean checkout with Python 3, a host C compiler, make and the normal
Bender build dependencies. On macOS arm64:

```sh
make -j6 all
make test-wpo-evidence
```

To add the original public-domain Gabriel Takr case, provide the Stalin
benchmark source. The existing generator checks all 100 function shapes.
Use a new output path:

```sh
make test-wpo-evidence ARGS="--takr $HOME/Development/Projects/stalin/benchmarks/takr.sc --out build/trace"
```

The AI-authored runner compiles Tak, N-body and FASTA twice with the same
compiler and optional Takr input. It enables `--native-telemetry`, disables
the JIT and automatic profiling and varies the same seven WPO flags as
`bench/bench_all.py`. It checks exact stdout against the tracked oracles
and records source, image and executor C hashes, entry names, compiler
decisions and `--work-profile` data in `report.json`. A mismatch stops
the run. The original logs and generated files stay beside the report.
Do not benchmark these instrumented executables.

Use `native-executors.txt` to map local executor IDs to names within one
image. Identical executor C means the emitter produced the same text, even
if wrapper paths, runtime data or code layout differ. A changed hash alone
does not identify a useful transformation. Compare both files. A listed
executor is not evidence that the VM entered it. The runtime profile lists
at most ten functions per metric. Missing rows may be below the cutoff;
counts of operations measure work, not cycles. Do not infer that all
operations in a function used its most specialized loop variant.

## Static evidence from saved benchmark images

The `8ee304cd7` serial build and `5d46eba68` four-worker screen each
emitted byte-identical WPO-off/on executor C for eight of nine Game cases.
FASTA changed in both. The earlier screen also changed Tak and left Takr
unchanged. Compare `native-native/native.c`, not the adjacent application
wrapper `native.c`. From the original integration checkout:

```sh
base=../wpo-runs/native-wpo-8ee304cd7
for folder in "$base"/off/game/images/*; do
  name=${folder##*/}
  cmp "$folder/native-native/native.c" "$base/on/game/images/$name/native-native/native.c"
done
otool -tvV -p _nxls_nx_3_2 "$base/on/game/images/nbody/native" | awk '/^_nxls_nx_3_7:/{exit} /[[:space:]]bl[[:space:]]/'
```

### N-body: follow SBCL's representation choices

In these images executor 3 is `advance`. The arm64 Bender helper
`_nxls_nx_3_2` already contains `FSQRT` and `FDIV`. Both builds contain
seven static direct call sites in that helper: strip-call eligibility,
exact math primitive verification, poll cache fill and four quantum
refills. Some sites are conditional slow paths. The SBCL `NBODY-ADVANCE`
comparison in the handoff has neither `BL` nor `BLR`. The function
boundaries differ. Comparing static instruction totals as latency would
be misleading.

The Bender port uses mutable ordinary arrays of boxed numbers. The SBCL
port declares specialized double arrays and safety zero. The Bender
`TVEC_BOUNDS` switch targets typed vectors. A successful bounds fixture
does not establish a proof for ordinary arrays. `tools/native-loop-strip-nest.ben`
also checks stores before hoisting reads. Here velocity stores can be
observable through aliases. First measure actual variant entries, then
investigate carrying an entry proof across calls when array identity,
length, element representation, primitive identity and relevant effects
are stable. Preserve aliasing, mutation order, poll and GC obligations.
Use the existing boxed path whenever the proof fails.

### Tak and Takr: distinguish self and mutual recursion

Tak loads its own closure. The AArch64 WPO planner uses
`tools/bytecode-private-recursive-verify.ben` to certify a bounded numeric
self-call chain. `tools/native-private-recursive.ben` emits a recovery
materializer. Takr instead calls distinct definitions through a generated
graph. Its edges cannot simply be treated as calls to self. Use the
Chez-style known-call analysis to identify a closed component and check
the actual binding at every speculative edge. A future shared calling
convention must restore each original callee, argument sequence, caller
and PC on exit. Retain VM execution for mutable or unresolved bindings.

### FASTA: distinguish a changed prefix from a faster generator

The screen added a captured numeric prefix for executor 1 (`gen-random`).
Inspect `emit-random` and `select-char` as well. Establish whether the
prefix reduces dispatches without introducing repeated exits. Keep
the original sequence, floating-point comparisons and output ordering.

## Architecture decision

The three reference compilers solve different parts of this problem:

| Source studied | Mechanism | Bender decision |
|---|---|---|
| [Chez Scheme: direct calls](https://github.com/cisco/ChezScheme/blob/e708238e1f2f95f299c46d9ab4122e6532b3ac05/s/cpnanopass.ss#L1502) and [FP variables](https://github.com/cisco/ChezScheme/blob/e708238e1f2f95f299c46d9ab4122e6532b3ac05/s/cpnanopass.ss#L3088) | Match call arity to a known procedure clause; track related variables together when choosing floating-point storage. | `tools/wpo/call-targets.ben` tracks self and lexical children through moves and joins. Extend resolution only with binding stability and arity evidence. Start by explaining the rejected Takr edges. |
| [SBCL: representation selection](https://github.com/sbcl/sbcl/blob/769adf26d10f1a2b03e7ca69af0ebc6fba9bd22b/src/compiler/represent.lisp#L1074) | Consider storage class restrictions and operand costs; insert representation conversions and report expensive choices. | Keep `early-facts.ben` semantic. Estimate conversions on all incoming and outgoing edges before selecting an unboxed live range. Report the specific use that forces boxing. |
| Stalin distribution README, paragraphs on closed-world analysis and per-expression representation | Infer recursive unions, choose representations and analyze lifetime across a closed program. | Use `tools/wpo/seal.ben` to delimit valid closed-world assumptions. Where dynamic behavior survives, require guards or conservative summaries. `budget.ben` ranks proven scalar candidates; it cannot grant a proof. |

The external source references describe compiler designs. The measured
SBCL binary and local Bender sources supply the workload-specific evidence.
`early-inference.ben` operates on a separate SSA capture. It explicitly
does not mutate the production compiler. Connecting more of its results to
native emission requires mapping each proof back to the exact compiled
definition and operation. Matching function names alone would be unsound.

Use the existing compiler stages. Resolve lexical targets and effects
first, propagate representation facts through SSA, specialize only where
the context and code-size budgets allow it, then inspect portable C and
the host compiler's output. Feed refusal evidence back into the next
analysis iteration. No second IR, LLVM dependency, unsafe mode, automatic
WPO promotion or benchmark-specific compiler branches are required.
The next decision should depend on which cost survives in the executing
path. Compare with C, SBCL and Chez on identical inputs and collect
isolated, alternating release timings separately.

## Stage 1: keep resumable recursive calls

The AI-authored planner change retains an existing verified native chain
when a definition has multiple self-call sites and is within the first 64
accepted recursive candidates. Later definitions with the same verified
descriptor identity reuse that decision across the cutoff. That chain can resume at the caller's
original PC. The WPO numeric executor only admits entry at PC zero.
Keep its existing selection for other eligible cases, including when the
ordinary recursive tier is disabled. `BENDER_NATIVE_EXPLAIN_RECURSION=1`
reports `prefer-resumable` for this overlap; the build log and generated
code establish what was finally emitted.

The instrumented Tak fixture went from 167,877,048 interpreted dispatches
and 23,223,002 VM exits to 11,033 and 1,002 respectively, matching the
WPO-off control. Ordinary recursive descriptors are outside the frame
executor counters, so a zero `native_ops` count here does not imply that
Tak ran in the interpreter. In that earlier run Takr had 100 rejected
captured environments and 413,466,304 interpreted dispatches.

At `ec487bdaf`, the separate guarded component path attached 100 light
frames for Takr and reduced interpreted dispatches to 15,804. The
self-call planner still refuses these closures. See the [four matched
work profiles](../../bench/results/stage1-work-ec487bdaf.json).

The AI-run ARM64 disassembly of the telemetry image confirmed a floating
comparison (`fcmp d1, d0`) and four direct branch-and-link instructions
from `_nf_1` to `_nf_38`, `_nf_12`, `_nf_18` and `_nf_2`. These calls
correspond to descriptor guards at original PCs 5, 9, 13 and 16 in
`takr/on/app-native/native.c`. The register operands at the comparison
do not imply that the entire call chain uses an unboxed ABI. Inspect with
`otool -tvV -p _nf_1 build/component-trace/takr/mutual/app` after the
documented evidence run with that output directory.

### Rerun the interleaved comparison

Requires macOS arm64 with native executors, Python 3, cc, SBCL, Chez Scheme
(`CHEZ_BIN` can override its path), the original Stalin `tak.sc` and the
pre-change tools at `f5fe4e626`. Use a fresh output directory. The reference
tools are executable input; use a trusted local checkout.

```sh
make -j6 all
git worktree add --detach ../stage1-reference f5fe4e626
make bench-wpo-recursion ARGS="--reference-tools ../stage1-reference/tools --tak-source $HOME/Development/Projects/stalin/benchmarks/tak.sc --out build/paired"
```

The runner uses one Stage 1 executable and changes only the tool directory
between WPO builds. All compilation precedes timing. It requires a changed
executor C hash versus the earlier WPO planner and equality with ordinary
native code for these fixtures. Each process must match the output oracle.
One warm-up precedes full rotations through every run position. SBCL and
Chez run as scripts, so their whole-process times include source loading.

The [28 December rerun at `02bae21bb`](../benchmark-archive.md#stage-1-recursion)
retains [all 100 timed launches](../../bench/results/stage1-recursion-02bae21bb/results.json).
The revised executor hashes again match WPO off for both programs.
Keep the following earlier measurements separate.

Apple M2 Pro, median milliseconds, six Tak blocks and eight Fibonacci
blocks. Recorded one-minute load ranged from 2.76 to 3.67. No quiet-host
filter was applied. See [samples, order and hashes](../../bench/results/stage1-recursion-f5fe4e626/results.json).

| Workload | Native off | Previous WPO | Revised WPO | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|
| Tak | 547.03 | 1624.42 | 541.01 | 55.28 | 187.80 | 147.20 |
| Fibonacci, 1 worker | 104.16 | 281.30 | 104.41 | 58.99 | — | — |
| Fibonacci, 12 workers | 20.51 | 43.00 | 20.85 | 9.67 | — | — |

These measurements recover ordinary native performance on the three
tested rows. They establish neither a gain over ordinary native nor a
whole-suite speedup. No matching SBCL or Chez worker ports were available.
