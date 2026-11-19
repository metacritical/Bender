# Weighted numeric loop: resident-register experiment

**AI-authored implementation, tests and measurement; user-directed.** This is a
new exact-pattern scalar reduction experiment, not the held S5 general-loop
experiment. The frozen S5 wall NO-GO is unchanged and was not rerun or tuned.
No claim about spectralnorm, SBCL, Rust or whole-application speed follows.

## Deployment correction from the later coverage study

The later multi-workload census found **zero resident weighted matches on this
host's normally source-compiled fixture**, even with emission opt-in. Source
compilation sets HASENVS from a non-NULL zero-length environments allocation
(flags0x60dc0000); the new matcher rejects that bit although the environment
count is zero. The synthetic assembled descriptor used below lacks that bit.
Thus the measured1.864× result is valid for the explicit exact-bytecode
descriptor experiment, **not proof that normal AOT source generation deploys
this resident region**. The AOT entries/ops cited below prove only generic
frame-executor activation. Source-word equality alone missed this metadata
mismatch. No runtime/matcher correction or new performance run was made in
the study; the gap is reported rather than silently fixed.

## Result

On this ARM64 host, the measured weighted-reduction candidate is **1.864× as
fast as the generic native executor** in the fixed same-executable comparison:

| Metric | Generic control | Resident | Resident/control |
|---|---:|---:|---:|
| Median timed interval, 100 calls | 401.906 ms | 215.337 ms | geomean **0.536396** |
| Median whole-process retired instructions | 8,429,142,934.5 | 3,025,614,001.5 | geomean **0.358982** |
| Median whole-process cycles | 1,333,835,751.5 | 719,824,338 | geomean **0.540493** |

Paired-bootstrap95% intervals, fixed seed20261117/10,000 resamples:

- elapsed ratio `[0.533890, 0.538726]` (**46.36% less elapsed**);
- retired-instruction ratio `[0.358878, 0.359093]` (**64.10% fewer instructions**);
- cycle ratio `[0.537898, 0.542984]`.

These intervals describe the fixed within-run sample, not systematic uncertainty
across machines, compilers, layouts or workloads. Same-executable explicit
selection removes the previous cross-build layout confound, not every source
of bias. No trials were trimmed, selected, repeated or adaptively lengthened.

## What was actually measured

```bender
(defn weighted-reduction [n scale]
  (var total 0)
  (var i 0)
  (while (< i n)
    (+= total (* i scale))
    (++ i))
  total)
```

Both variants execute identical nine-word original bytecode. One executable
contains a generic descriptor910 and resident descriptor911; it explicitly
attaches the chosen descriptor, never publishes both to the ambiguous lazy
registry. Exact word/shape equality is asserted before execution.

Each child runs `n=1,000,000`, `scale=0.25`, 100 calls: **100 million loop
iterations**. The timed interval includes 100 VM resumes, 99 fiber resets,
result checks and checksum additions. Initial fiber allocation and printing
are excluded. Quantum is0; every backedge still calls the normal poll helper
and executes its no-budget/auto-suspend check. This does not measure frequent
interrupt/resume overhead. Whole-process counters additionally include startup,
allocation, printing and teardown, rather than the timed interval alone.

Protocol: one excluded warmup per variant;16paired trials alternating AB/BA;
fixed120-second process-group timeout; all exits/output bits retained and
checked. All32kept children and2warmups exited0. Identical checksum bits:
`42a6bcc2a117c000`. No SBCL run or comparative assembly claim was made.

Normalized whole-process instruction medians are approximately **84.29 →30.26
instructions per loop iteration**. These are whole-process counts divided by
100M, **not direct hardware counts of only the loop body**. They replace no
previous spectralnorm estimate and do not establish 150–200 →30 for that loop.

## Actual hardware residency

Apple clang21, ARM64; both runtime and harness compiled `-O3 -g
-ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math`, native enabled,
telemetry disabled for measurements. The same inline NaN-box prelude normally
used by deployed generated code is shared by both descriptors. No fast-math,
LTO, architecture-specific tuning or poll batching was introduced.

The **measured executable**, disassembled with `otool -tvV`, has this continuing
resident loop path (addresses omitted):

```asm
fmul d12, d9, d11       ; product = scale * i
fadd d10, d10, d12      ; total += product
fadd d11, d11, d13      ; i += 1
mov  w0, #1
bl   _bender_native_poll
cbnz w0, interrupt_exit
fcmp d11, d8
b.mi loop
```

**Eight caller-side instructions on the continuing path**, plus instructions
executed inside the poll helper. The requested multiply and accumulator add
are one hardware instruction each. Counter, comparison, control and polling
remain real overhead; this is not a five-instruction whole loop.

The live n/scale/accumulator/counter/product use `d8`–`d13` and remain resident
across the poll call via the ABI's preserved registers. No frame loads/stores
or stack spills occur on that continuing path. The function saves/restores
preserved registers at entry/exit; it materializes boxed slots on interruption
or loop completion. The generic path repeatedly reloads/guards/unwraps source
slots and boxes/stores intermediate results.

## Safe bounded implementation

New `tools/native-numeric-loop.ben` is an exact-shape recognizer/emitter, wired
with four small lines into the existing loop executor and installed-tools list.
It is **OFF by default**; emit with `BENDER_NATIVE_NUMERIC_LOOP=1`. Current
four arithmetic opcodes and32-bit bytecode are unchanged. No inferred hint is
accepted as unchecked proof.

Eligibility: required arity2, slots6, no constants/captures/children, exact
nine-PC operand shape and harmless flag mask. Head2 checks n/scale/acc/i are
numbers; n/i are integral in `[0,1e6]`, `i<=n`, and scale/acc in `[-1e100,1e100]`.
Products and sums stay finite throughout at most1M remaining iterations.
Nonfinite/out-of-domain inputs take the unchanged generic path at the original
head before effects. A resumed accumulator can exceed the entry bound and
correctly fall back; residency is not promised for all resumed inputs.

The arithmetic order is separate multiply, add, counter add; contraction is
disabled. Platforms with `FLT_EVAL_METHOD!=0` fall back to generic code rather
than silently retaining wider precision. Each attempted backedge polls once
at originalPC7. Interrupts flush acc2/i3/condition4/product5 and park at the
unexecuted jump. Completed loops flush state and exit at return8; a zero-trip
exit preserves incoming acc/i/product exactly, including heap sentinel roots.
All original entryPCs remain available; no arbitrary call, allocation or heap
pointer exists only in native locals across the resident region.

## Correctness and activation

Independent strong read-only design/implementation review approved this bounded
scheme; execution is separately verified:

- Standalone direct/control/resident and VM/control/resident matrix passed
  budget1, budget2, portable dispatch, nointerrupt, ASan+UBSan. Exact numeric
  bits, all original entryPCs, all parked slots/flags/PCs, wrong types, method
  effects once, GC, zero-trip heap sentinel, retirement order, forced decline,
  exact-word mismatch refusal and parked-slot mutation are covered.
- The final parked-mutation fixture was recompiled/rerun against all five
  existing runtime objects after its final source update; all five passed.
  An additional `BENDER_NO_NANBOX` + portable-dispatch budget2 build also
  passed the final fixture (nonnanbox build/log beside the matrix artifacts).
- Sanitizer evidence retains the known custom-fiber-stack ASan warning;
  this is not a warning-clean or universal sanitizer claim.
- Separate telemetry binary asserted **100 resident-region entries,
  100M backedges, zero fallbacks** on the measured workload. Both descriptors
  entered100times. Telemetry observations are activation proof, not trials in
  the timing results.
- Emitter verifies actual source-compiled bytecode matches the exact assembly
  pattern; adding that source witness produced byte-identical descriptor files.
- Actual AOT image output matches the interpreter (`124875` for n1000). Work
  profile reports weighted-reduction7entries/6073nativeops, proving deployed
  executor activation. First work-profile attempt lacked `BENDER_NO_PROFILE=1`
  and exited2; corrected configuration succeeded. Both logs retained.
- Default-off golden gate passed **492 cases byte-identical against HEAD**,
  with typed selection disabled to compare compatible old/native tooling.
  Evidence `/tmp/bender-weighted-golden-off.log`, scratch
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callgraph-golden-uNQs3Er1`.
  Final `make -j1 NATIVE_EXECUTORS=1 test` **FAILED, exit2** at
  `test/suite-lane-code-cache.ben:146`: expected `(d5 :refs)>900` after lane
  restart, actual assertion false; that suite finished65/66. The log is
  `/tmp/bender-weighted-full-native.log`. No retry or threshold relaxation was
  performed. The weighted feature is off by default in this run and no lane
  cache implementation changed, but that alone does not establish a root
  cause. Independent static diagnosis found that this threshold is not an
  ACK-protocol guarantee: the test emits1000spawns before waiting, while
  `proc.c:669–677` counts REF only after worker ACK; pre-ACK repeated DEFINEs
  are legitimate. Existing test lines267–274 already use a warmup for the
  analogous slow-ACK issue; runtime comments1476–1483 describe scheduling
  sensitivity. The failed run passed correct result and registered=2 checks,
  but did not print actual d5 counters. Delayed ACK is a supported hypothesis,
  **not a proven cause of this occurrence**. No runtime/test edits or reruns
  were made. **Broad integration is not accepted/clean pending diagnosis.**
  Earlier full-suite passes belong to the preceding hint slice, not this
  final loop-integration run.

The initial budget1 correctness run hung because a test incorrectly assumed
mixed-type `<` raises: Bender comparisons use total ordering, so numeric i was
always below a string n. The parent stopped the run, retained logs/sample, and
corrected the fixture to finite mixed-type cases. No production optimization
was changed to hide it; no timed trial had begun.

## Reproduction and evidence

Plan/protocol: [numeric-loop-residency-plan.md](numeric-loop-residency-plan.md),
[numeric-loop-measurement-protocol.md](numeric-loop-measurement-protocol.md).

```sh
# Correctness (private roots required)
BENDER_AOT_TEST_ROOT=<root> XDG_CACHE_HOME=<cache> \
  sh test/suite-native-weighted-loop.sh
# Build only, then inspect assembly and validate activation before timing
BENDER_WEIGHTED_MEASURE_ROOT=<new-root> sh test/native-weighted-measure-build.sh
# Fixed experiment; output path must not already exist
python3 test/native-weighted-measure.py <root>/measure-0 <root>/fixed-pairs
```

Measured root `/tmp/bender-weighted-measure-4NE9MdpF`: source/product manifest,
compiler/flags, generated C, executable disassembly, activation, source-witness,
AOT-image logs, every trial stdout/stderr/status, raw CSV, summary and hashes.
Frozen pretrial manifest SHA256:
`46e3b8922cba12463eea89a84a433875bad3411486a88581512c8863678b3ee2`.
A later Make rebuild changed the generator executable `build/bender`; the frozen
manifest is NOT overwritten. Measured executable/runtime/generated C and other
measured source artifacts remain the pinned inputs. Treat the frozen generator
hash as historical build provenance, not the current working-tree product.

Correctness roots:
`/tmp/bender-weighted-validation-fixed-SNeQxBDV/artifacts/native-weighted-loop-pecOYAnU`
(final `*-final` logs) and initial retained failure
`/tmp/bender-weighted-validation-F1XUyWMd` with
`/tmp/bender-weighted-hang-sample.txt`.

## User-authorized integration follow-up

The user explicitly authorized landing after the prior hold. Independent review
approved a deterministic correction to cache-test sections1/5: keep each cold
1000-spawn result and exactly two installs, assert DEFINE+REF=1000 and
redefines=DEFINE−2, then issue a separate post-ACK1000-spawn burst requiring
exactly1000REF/0DEFINE/0new installs. Cold-start coverage is not prewarmed,
thresholds are not lowered, no sleeps or lane-runtime changes were added.
The corrected focused test passed73/73. The subsequent single serial
`make -j1 NATIVE_EXECUTORS=1 test test-native-weighted-loop` completed **exit0**:
152 helper summaries, **31,423/31,423 helper assertions**, zero helper skips,
standalone alias147checks, compile-only examples, and all five weighted modes
including qualified ASan+UBSan. Log `/tmp/bender-numeric-integration-native.log`;
weighted scratch
`/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/tmp.PcPZduW4qB/native-weighted-loop-qPz4583P`.
**The integration hold is resolved for this patch**; the prior failed gate
remains historical evidence, not silently relabeled green. See
[numeric-loop-integration-plan.md](numeric-loop-integration-plan.md).
Original failure evidence and the frozen performance experiment remain intact.
The weighted matrix is now registered as `test-native-weighted-loop`, required
by `test-executors`; raw16-pair observations and provenance are checked in under
[numeric-loop-evidence](numeric-loop-evidence/), not only temporary storage.

## Limits / next work

This is a useful measured exact-pattern extension, **not generalized loop
inference**. Arrays, dot products over memory, nested loops, unknown calls,
ordinary spectralnorm/nbody, and arbitrary hinted loops are not newly covered.
The guard-and-flush framework can inform the next region, but requires its own
eligibility and state proof. Keep this feature opt-in; no default-on rollout,
push, broad S5 acceptance or whole-objective completion is claimed. User-authorized
integration follows the independently reviewed test correction and green serial
gate above.
