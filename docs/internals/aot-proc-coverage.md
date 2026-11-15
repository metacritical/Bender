# AOT on proc code: zero kernels, and why

> Note (AI-authored): the `file:line` references below name `bytecode.c`, `compile.c`, `specials.c` and `tools/callgraph.ben` as they were when this was written; those files have since been split into modules, so the line numbers no longer match. See [callgraph-modules.md](callgraph-modules.md) to find the current location.

Historical measurements on `bench/cross-runtime/wave.ben` at `60cfe06b`
found no spawn improvement and no emitted native kernels for that program.
Neither result implies that all proc-using programs must remain interpreted:
a proc may call an eligible native function. See the corrected evidence below.

## AOT does not help spawn

Standalone binaries built with `bender --aot /tmp/waveaot.ben -o wave-aot` and
with `--native --no-auto-pgo`, min of 2, `BENDER_LANES=11`:

| N | interpreter us/spawn | AOT us/spawn |
|---|---:|---:|
| 100,000 | 8.04 | 8.23 |
| 200,000 | 7.11 | 7.11 |
| 500,000 | 8.76 | 8.69 |

Dead even, which is the expected result: the routed-spawn cost is C runtime --
closure marshal 1.089 us, self-pipe drain 3.22 us, channel lock/queue/post --
not bytecode dispatch, so compiling the Bender-level loop changes nothing. A
standalone binary changes startup, not the spawn path. Do not expect AOT to
move any number whose profile points into `src/core/`.

## The native tier emits ZERO kernels for this program

    native-skip 2 while types not proven: params [] ret nil
    native-skip 3  types not proven: params [] ret ?
    native-lib 0 kernels

Kernels are GENERATED, not drawn from a fixed library: `tools/callgraph.ben`
emits one C kernel per eligible program function ("one site, one kernel") and
`tools/loop-executor.ben` emits Tier-B loop executors per descriptor, both
driven by the program's own call graph at AOT time. So "add more kernels" is
not the lever.

The gate is not the problem either. `abi-return-types`
(`tools/callgraph.ben:309-313`) admits `:array :nil :bool :value :tuple
:string :keyword :symbol :table :struct :buffer :fiber :function :cfunction
:abstract :pointer` -- boxed values are perfectly emittable.

**The real reason is ARITY, not types.** `tools/callgraph.ben` starts the
candidate flag at

    (var concrete (and (> (length pt) 0) (not (d :vararg))))

so a zero-arity function is refused before any type is examined. With the
diagnostic corrected (see below), `wave.ben` reports:

    native-skip 0 thunk  zero-arity: no ABI inputs ... : params [] ret nil
    native-skip 1        zero-arity: no ABI inputs ... : params [] ret ?
    native-skip 2 while  zero-arity: no ABI inputs ... : params [] ret nil
    native-skip 3        zero-arity: no ABI inputs ... : params [] ret ?

All four. Not one is a type failure. Confirmed directly: a probe with
`(defn with-param [x] ...)` and `(defn zero-arity [] ...)` emits exactly one
kernel, and the zero-arity function is refused even though its return type is
the fully proven `:long`.

This establishes the current emitter's eligibility rule, not its necessity.
Zero arity does not imply captured inputs: a function can use only constants
or globals. Captured-environment lowering and zero-argument eligibility need
separate analysis before calling the restriction structurally necessary.

`proc/spawn` calls its entry with no arguments, so conventional zero-arity
entries encounter this gate. A parameter-taking function called by the entry
can still be eligible; proc-using code is not categorically excluded.

### CORRECTION: library signatures are NOT the fix

An earlier version of this document concluded that the blocker was
`tools/infer.ben`'s missing standard-library signatures -- `pure-calls`
(`:152-165`) holds seven entries, six libm wrappers and two u64 casts, and is
a LOWERING table (`math/floor -> floor`) rather than a signature registry, so
every other cfun including the proc/ev/channel API infers `:unknown`. That
observation is true but it is NOT the operative cause: arity refuses these
functions first, and adding signatures would not have emitted a single extra
kernel for `wave.ben`.

Signatures remain mildly useful for functions that DO take parameters and call
cfuns, and that is now tracked as a low-priority item. The real question for
proc code is different, and open:

- can a proc entry thunk be made eligible at all -- e.g. by passing its
  captured environment as an explicit ABI parameter?
- or is the Tier-B loop-executor path (`tools/loop-executor.ben`), which
  compiles loop bodies rather than whole functions, the right tier for proc
  bodies instead of the kernel path?

Partly answered now, by measurement.

### Loops are the EXECUTOR tier's job, and it does accept them

A function with a loop is refused by the kernel tier for a third, separate
reason:

    native-skip 1 hot loop requires resumable VM quantum polls

That is correct and expected: a kernel is straight-line C with no preemption
points. Loops belong to the Tier-B frame-executor tier
(`tools/loop-executor.ben`), and it DOES accept exactly this function:

    native-executor 1 hot

Two prerequisites that are easy to miss. The emitting side needs
`BENDER_NATIVE_EXECUTORS=1`, and the RUNTIME must be built with
`make NATIVE_EXECUTORS=1` -- otherwise registration is refused at startup
("native executor registration refused id=1") and `build/.native-executors-mode`
reads `disabled`.

### Retracted blocker: local proc entry works; routed zero counts were invalid

This section previously claimed a registered executor is never entered from
inside a proc, based on `native_entries: 0` for both `BENDER_LANES=2` and
`BENDER_LANES=0`. Both arms were invalid and the claim is RETRACTED:

1. **The counters are per-thread.** Generated rows are
   `static BENDER_THREAD_LOCAL uint64_t nx_1_entries, ...` and
   `bender_work_report()` (atexit) prints the MAIN thread's snapshot. A routed
   proc executes on a LANE thread whose increments the report never reads.
   `native_entries: 0` measured a VM that never called the function.
2. **The `LANES=0` arm was not lane-free.** The probe calls
   `(proc/lanes-start 2)` itself, so spawns routed regardless of the
   environment variable. Both arms were the same routed case.

Positive evidence that executors enter inside procs:

- Local-spawn arm (no lanes, one VM, counters on the executing thread):
  `native_entries: 128`, `native_ops: 89,984` for 64 procs calling a 200-iter
  `hot` -- direct proof.
- Routed arm under `-DBENDER_NATIVE_ATTACH_DEBUG`: 64 lines of
  `native-attach: attached def name=hot len=10`, one per proc's marshalled
  funcdef copy. This proves descriptor attachment, NOT executor entry:
  `vm_native()` performs attachment in a separate branch; subsequent entry
  still depends on reaching a permitted PC and passing revalidation. A
  lane-local entry count or direct execution trace remains the stronger check.
- Timing A/B of the same 4-proc x 4M-iter script, both binaries on the
  executor runtime, `BENDER_NO_PROFILE=1`: native image 0.194 s user vs plain
  VM image 0.272 s. Directionally consistent; magnitude at this scale is
  noise-dominated and makes no speedup claim.

**The demonstrated measurement defect is telemetry:** `--work-profile` omits
lane-thread work because it snapshots main-thread counters. A multithreaded
program need not perform native work on its lanes, so not every such program
necessarily has omitted native entries. Until per-thread rows are summed or
reported per lane, use lane-local entry instrumentation for routed execution
claims. Attach-debug establishes attachment only; timing A/B is supporting
performance evidence, not an entry counter.

Note also that `bench/cross-runtime/wave.ben` cannot answer this question at
all: all four of its functions are zero-arity thunks, so it emits zero
kernels AND zero executors (`native-lib 0 kernels`, no `native-executor`
line). There is no native code in the wave to enter. The proc-body question
must be asked on a program with a param-taking function, which is what the
probes above use.

### (Superseded) The original observation

With everything above satisfied, the same `hot` function:

| context | `native_entries` |
|---|---:|
| called directly on the main VM | **128** |
| called from a proc body, `BENDER_LANES=2` | **0** |
| called from a proc body, `BENDER_LANES=0` | **0** |

The old interpretation of this table ("AOT accelerates non-proc code only")
is retracted. The environment variable did not disable explicitly started
lanes, and the counters did not observe those lanes. Local proc execution is
positively demonstrated; direct routed entry counts remain uncollected.
There is no measured routed-entry failure here that justifies a runtime fix.

The original missing-signatures diagnosis was also not the first refusal
reason for wave.ben: the arity gate fires before types are considered.

Scope note before anyone starts: a signature asserts a CONTRACT. Declaring a
return type that the C implementation can violate (e.g. a cfun that returns nil
on one path and a tuple on another, declared as `:tuple`) would let the emitter
generate code on a false premise. Each declaration needs checking against the
C source, which is why this is a bounded audit rather than a bulk edit.

## A misattributed diagnostic (worth fixing first)

In `tools/callgraph.ben:3947-3954` the `cond` reports `"types not proven"` for
ANY `concrete = false`, including causes that are not type-related at all:
`dce-dead-ids` membership, a `:u64` parameter or return, a name shadowing a
declared extern, and duplicate site registration.

That is why the output above said `while types not proven: params [] ret nil`
when `:nil` is in fact an admissible return type -- the real cause was arity,
hidden by the message.

**FIXED.** Both emission paths (the kernel path and the lib path carried
identical copies of the gate) now thread a `why` string through a `refuse`
helper, first reason wins, and report it instead of the funnel message.
Reasons distinguished: zero-arity, vararg, provably dead, param type outside
the ABI set, `:u64` param, `:u64` return, return type not proven, and
extern-shadowing. Verified by the correction above -- the fix immediately
overturned this document's own prior conclusion, which is precisely what it
was for. Gates: suite-callgraph 256/256, suite-aot-multiseed 36/36,
suite-aot-quantum 5/5, suite-aot-release 14/14, suite-aot-size 13/13,
suite-dce-reachable 12/12, suite-dce-strip 61/61, suite-dce-harness 2/2,
suite-hinted-export 81/81, suite-autopgo 98/98, suite-native-dispatch 24/24,
suite-native-fiber 52/52, suite-native-joint-dispatch 28/28.
