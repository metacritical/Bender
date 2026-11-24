# Fannkuch: Bender bytecode/native executor versus SBCL machine code

AI-authored investigation and optimization under user direction. The user
proposed comparing the same program at the Bender bytecode and native-machine
levels against SBCL machine code and applying the same method to TTFX.

## Frozen behavior and performance

Both implementations produce the exact Benchmark Game output. The earlier
five-pair report recorded Bender native AOT / SBCL at **14.912x**
(bootstrap 14.606–15.225). Its ignored local evidence root is no longer present,
as disclosed in `benchmarks-game-sbcl-nine-results.md`, so this number is a
historical report rather than independently reproducible frozen evidence. A
later local candidate study used a faster host state and measured Bender at
3.245 s versus SBCL at 212.84 ms, or 15.183x; that study is candidate-only and
is not a baseline/candidate codegen comparison.

## Artifact pipeline

For Bender the comparable chain is:

1. `bench/benchmarksgame/fannkuch.ben` source.
2. Function bytecode: `count-flips` has 27 instructions and `fannkuch-core`
   has 60. Reads are callable-container `call1`/`calli` operations; writes are
   `put`/`puti`; loop latches preserve original-PC polling.
3. Generated native executor C: the functions are not admitted to raw kernels
   because loops require resumable VM quantum polls. Tier-B state machines
   retain boxed frame slots, tag/bounds guards, original-PC exits, array helper
   calls, and polls.
4. Linked arm64 machine code: calls remain to array read/write helpers,
   `bender_native_set_pc`, and `bender_native_poll`.

The matching SBCL port declares `simple-array fixnum` work arrays and fixnum
locals. Its disassembly contains direct indexed `LDR`/`STR`, tagged-fixnum
`ADD`/`SUB`, inline flip loops, bounds/error traps, and no allocation or
function call in the hot core. Three vectors are allocated once outside it.

## Measured explanation

At N=10 the pre-change Bender profile recorded:

- 1,229,541,492 native executor operations;
- 15,225,862 interpreted dispatches;
- 3,628,804 interpreted calls;
- 13,492,902 VM exits;
- 3,628,801 native boundary exits;
- 177,235,270 GC barrier calls;
- only 7,725 allocations and no GC cycles.

`count-flips` accounts for 968.3M native ops and exactly 3,628,800 exits, one
per permutation. Sampling independently found its array stores/barrier helper
and callable-array reads hottest. These Bender-side measurements make boxed
mutable-array and boundary machinery the leading observed causes; the low
allocation count and zero Bender GC cycles argue against Bender collection as
the dominant cost in this run, but they do not by themselves prove a complete
cross-runtime causal decomposition.

## First reusable fix

The agent-implemented first fix skips `bender_gc_barrier` only when a successful
array overwrite stores a value whose tag is NIL, BOOLEAN, NUMBER, CFUNCTION or
POINTER. Those are exactly the tags for which the barrier already increments
telemetry and immediately returns before strict-export checks, page dirtying,
page lookup or cross-fiber recording. Growth retains the full barrier path.
Heap values still call it. `BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE` is the compile-
time kill switch.

Measured effects at N=10 against the frozen pre-change Bender image:

- barrier calls: 177,235,270 -> 13,142;
- median: 3,679.41 ms -> 3,232.26 ms;
- ratio: **0.8785**, about **12.15% faster**;
- exact stdout retained.

On n-body, an independent array-heavy workload, the measured median changed
12,307.65 ms -> 11,279.19 ms, ratio **0.9164**, about **8.36% faster**. These
are loaded-host medians rather than final bootstrap claims, but the work-count
collapse and two-workload direction justify retaining the mechanism subject to
the full gates.

The full native differential matrix passes, including heap-value barrier count
and survival. Immediate tag cases are pinned for nil, boolean, negative zero,
cfunction and pointer. The kill-switch amalgamation compiles.

## Residual work visible in the machine-code comparison

Barrier elision does not change the 15x Bender/SBCL result materially because
SBCL still has unboxed contiguous fixnum arrays and direct register arithmetic.
The next compiler mechanism should be a guarded proven-array indexed lowering:
remove polymorphic callable-container dispatch at inferred `:array` sites,
preserve boxed values initially, perform exact index/tag/bounds checks, and
fallback at the original PC before mutation/growth/error. The later stage is a
separate specialized element representation with alias/mutation/GC contracts.

Bender must preserve cooperative original-PC polls and materialize boxed frame
state at every firing poll/effect/deopt. SBCL's exact installed arm64 build is
precise GENCGC but not `:SB-SAFEPOINT`; it separates descriptor and
non-descriptor registers/stacks rather than using a general PC-to-slot bitmap.
That representation partition and auditable root-publication protocol are
transferable. Its safepoint mechanism should not be copied into Bender's
fiber/C-stack model.
