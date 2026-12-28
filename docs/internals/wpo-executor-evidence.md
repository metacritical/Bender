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
