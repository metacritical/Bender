# Desktop JIT: implementation plan

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

**Scope update:** this is the plan for the external Clang desktop harness.
The [automatic image tier](auto-jit.md) is a separate, smaller in-process
backend with no external compiler or live descriptor publication.

**Implemented checkpoint:** the [opt-in arm64 macOS command](../../tools/desktop-jit/README.md)
now transitions a real running owner VM from interpreted calls to a freshly
compiled straight-line arithmetic leaf or bounded scalar reduction. It uses synchronous compilation
between invocations and a restricted input language; the asynchronous queue,
general hot-function detection and running-loop entry below remain separate.

AI-authored plan under user direction. **First deliverable:** in a separate
desktop harness, start pi sum in the interpreter, identify its active loop,
compile the existing AOT executor on demand, and finish the same computation
with that executor. Prove when it first ran, that every interruption is
still at the right instruction, and what compilation cost the user in real
elapsed time. A faster startup-to-exit or Julia-parity result must be
measured; compiling a shared library is not either result.

This is the implementation sequence following the [backend feasibility
study and lifecycle requirements](jit-design.md), not a shipped JIT.
The production interpreter, AOT and PGO continue to work without any
runtime compiler. Keep all measured AOT optimizations in the shared path.

## Starting point and choices

* Start with ordinary arm64 macOS CLI, one process, one owner thread, one
  VM. Select a **separate build target** and then `BENDER_JIT=clang` in that
  target. Proposed target names below are work items, not existing CLI
  commands. Ordinary `bender`, iOS, and self-contained Steam releases need
  neither Clang at runtime nor a JIT entitlement. Test desktop Linux as a
  distinct platform before claiming support. Unsupported library validation
  or missing toolchain falls back without changing signing policy.
* Start with one optimizing tier: shared C emitter → Clang subprocess →
  shared library → owner-only selection. No persistent disk cache, second
  VM, background heap access, or code replacement in the first version.
  A cold Clang `-O3` compile/link of the historical Mandelbrot unit took
  ~109 ms on the probe host. The ~9 ms TinyCC result required source/header
  adaptations; the ~14 ms ORC result **excluded the C frontend**. Revisit
  these only if actual time-to-native dominates and their generated code
  passes the same tests. They are not dependency or performance promises.
* Use the current AOT runtime with normal 200-credit scheduling for the
  primary comparison. Pi sum has a measured native body, exact output
  `1.6448340718480652`, a checked [23-PC retirement census](../../bench/micro/pi-sum/results-2026-12-02/scalar-strip-carry-retire.json),
  and a comparable interpreter. Its saved matched executor has 23 words,
  10 slots and original-PC mask `0xff1ff`. These are fixture observations,
  **not** selection rules. Keep the experimental scheduler driver a separate
  factorial comparison; do not credit its gain to the JIT. Diagnose with
  telemetry enabled on both native arms; keep census instrumentation out
  of timed runs.

## Milestones and acceptance criteria

| Stage | Implementation and dependencies | Done when |
|---|---|---|
| **J2.0 — Freeze contracts** | Pin a runtime revision, target/config, trusted emitter and headers. Inventory every path that can create, switch or share VM state. Pick a closed fixture runner, not the normal REPL. Freeze the private job/getter protocol and fixtures. | Independent review signs off the admitted operations, owner identity, completion boundary and disposal rules. Record any still-blocked stages separately. |
| **J3.1 — One shared executor unit, offline** | Expose a structured single-definition emitter adapter; use existing eligibility, frame ABI, polls, FP guards, original words and mask. Emit one private descriptor getter plus the necessary common preamble; no image `main`, constructor registration, global registry publication or private AOT linkage. | From the same definition/config, compare the full descriptor and executor body against AOT. Link this unit **offline** into the differential harness. Test supported pi, an unsupported body, and debug mutation. Disabling the adapter leaves ordinary emission byte-identical. |
| **J3.2 — Owner and job lifecycle, no live code yet** | Build the harness-only owner/job table, capacity accounting, stale-job disposal and process runner. Exercise a fake compiler and simulated completion before loading anything. | Missing/late/failed/duplicate results, resource saturation, timeout, shutdown, owner-token reuse and AOT arriving during a job are deterministic tests. No worker receives a VM pointer; no leaked roots, process group or waiting thread. Normal builds contain no JIT hooks. |
| **J3.3 — First live attachment** | Start with a closed arithmetic leaf without captures or allocation, explicitly submitted **between invocations**. The owner snapshots a rooted target, emits C, and gives only immutable bytes/tokens to Clang. The VM can keep interpreting while the child compiles. Load, validate and commit only on the owner. Expand to pi sum after proving live array loads and exactly-once stores. | Native-entry counter changes after a successful completion; exact return, original PCs, slot bits, poll budgets and error paths match interpreter/AOT. An AOT-installed or changed definition remains untouched. An injected compile/link/load failure finishes interpreted. |
| **J3.4 — Hotness and running-loop entry** | Replace forced submission with bounded, saturating call and backedge sampling. Cover fiber-root calls as well as called functions. Use existing parked scheduler boundaries first. Install at a verified committed frame and let normal VM dispatch choose a permitted original PC. | A single long invocation starts interpreted and executes native code later, without restarting, replaying work or skipping a poll. Record observed hot PC, submitted/completed/first-native times and actual entry PC. No extra polling on JIT-off builds. |
| **J4 — Profitability and breadth** | Measure cold, warm and total elapsed on matched pi first; run the eight vendored workloads for correctness/regression. Add the five historical Track L applications as their capability restrictions are lifted. | Publish all arms, including unsupported or unprofitable functions, generated-code identity, compile failures, correctness oracles, per-stage times and paired results. No default change from a warm-only win. |

J3.1 can proceed independently of the harness mechanics. The compiler
runner and deterministic lifecycle tests can proceed in parallel after the
job schema is frozen. **Live attachment waits for both**. Collecting timings
waits for correctness and a second review of the implementation.

### First patch: an offline adapter, not a loader

* Add a proposed `tools/jit-executor-unit.ben` entry for a **live disassembly
  record**; use `eligible?` then `emit [id d &opt cont-pcs receivers inline-sites]`
  from `tools/loop-executor.ben`. Use conservative empty optional facts.
  Factor shared TU preamble assembly from `tools/callgraph-native-lib.ben`
  rather than copying it: headers, strict-FP settings and NaN-box helpers
  must match AOT. Keep any required helpers in the TU or reject that feature.
  Emit by construction; do not cut `native.c` at `cfun_executor_register`
  or assume a symbol named `nx_1_code` as the old feasibility probe did.
* Feed the same disassembly/config/state to both entry points. Start on
  ARM64 with scalar strips enabled and PC0 cloning disabled; loading the
  PC0 path affects strip selection. Compare executor C, exact descriptor
  fields and final code separately from the expected packaging differences.
  A DSO may use PIC and indirect calls; a raw address difference is not a
  semantic difference. Record target/config/headers, tool and runtime
  hashes, normalized hot-code listing and the checked output.
* Proposed standalone host modules: `jit-owner` for admission/roots/tokens,
  `jit-child` for spawn/deadline/reap, and `jit-attach` for owner-side
  validation, selection and retained handles. Keep these in an experimental
  harness directory at first; ordinary Make/Meson runtime lists must not
  acquire them. Add no VM opcode, public field or embedding ABI. Use a
  tiny internal hook only after the outer committed-frame route is tested.
* First CI artifact: offline generated unit, AOT reference, hashes, mask,
  interpreter/linked result plus park records, and a refusal reason for a
  negative fixture. **No Clang process inside Bender, `dlopen`, live attach,
  or JIT throughput claim in this patch.** This can be reviewed and kept
  independently of J3.2–J3.4.

### Review disposition

Two GPT‑6.2 Sol High subagents independently examined lifecycle/attachment
and the shared emitter/measurement path. The lifecycle reviewer **approved
starting J3.1 offline**, with J3.2 restricted to lifecycle tests. Live
attachment and in-flight entry remain conditional. The review did not
execute tests or approve a runtime patch. Its acceptance conditions are:

* Compare against the **actual AOT TU**, not two calls to the adapter; do
  not normalize away different arithmetic or guards. Prove the scalar
  strip ran, not just that pi returned the right answer. On a breakpoint
  or changed word the old descriptor must be rejected. Run the off-mode
  golden and native executor suites before declaring J3.1 complete.
* Admit only the closed leaf first. For pi, trace each of the 500 outer
  stores per invocation and the returned array value. Native retirement
  counters are partial; use a separate effect/commit witness for a claim
  about whole-execution replay. Do not compare instrumented throughput.
* A top-level `bender_continue` returning a genuine quantum interrupt is
  the first running-loop attachment test. Hold the **same rooted fiber**,
  drain on the owner, and resume normally. `bender_dobytes` retries quantum
  interrupts internally and is not this boundary. Record the fresh entry
  mask; the old trace's PCs 14 and 18 are test cases, not authorization.
  Force arrival at a park for deterministic correctness; separately measure
  whether a real compiler finishes before the application does.
* Fix the private getter interface before live work. Require a trusted,
  constructor-free library, closed dependency list and one runtime/TLS
  instance. Reserve AOT publication for owner boundaries before admission
  and seal it before live JIT selection; v1's skip hint and locked snapshot
  do not choose between JIT and a later AOT publication.
* Exercise real process-group cancellation even while using a fake
  artifact. Reap the **direct** child, ensure helpers in its process group
  terminate, and join the completion producer; do not assume grandchildren
  are directly waitable. Test stale delivery after closure without touching
  the old heap. Later source/REPL support requires its own admission review.

### How a job works

1. **Admission.** In the harness only, acquire an exclusive owner-generation
   token at initialization. Refuse token wrap. Reserve one job/completion
   slot and code-budget capacity before rooting. Start with the proposed
   caps from J1: 128 bytecode words, 32 frame slots, 256 KiB emitted C,
   8 MiB artifact, 16 MiB cumulatively installed, 5 s child timeout.
   Exceeding a cap leaves execution interpreted or in any valid AOT code.
2. **Snapshot.** Owner roots the function and all emitter/snapshot values
   before any allocating call. Capture exact words, shape, constant types
   and primitive bits, environment and entry obligations, flags, target
   triple, runtime build/ABI and emitter/proof versions. Use a digest for
   diagnostics, never as the authority to attach. Opaque pool values and
   captures are read live; do not embed closure or heap addresses in C.
3. **Compile.** Job state: `reserved → emitting → compiling → ready →
   installed | discarded`. Any pre-install stage can be cancelled. Run
   trusted Clang with fixed strict-FP/PIC flags, bounded output and a private
   directory, no shell command construction. Host and library must resolve
   against a **single** runtime/heap/TLS instance. A library getter exposes
   a harness-private size/version/config envelope and immutable descriptor.
   The compiler process cannot select a live definition.
4. **Install.** Drain only on the owner, outside native execution. Before
   loading discard dead jobs by generation and job ID; before mutation,
   recheck closing state, rooted target generation, current AOT selection,
   exact snapshot and descriptor via the current full verifier. Verify
   permitted entry mask, bounded metadata and expected getter contract.
   Only the success path publishes the descriptor and updates owner-local
   caches; no arbitrary Bender execution between validation and commit.
   An empty `native_code` alone is insufficient: a linked AOT candidate can
   still be pending lazy selection. Check the current v1 registry snapshot
   (`src/core/native_registry.c`); defer to normal AOT on a unique match and
   refuse JIT on ambiguity or a poisoned registry. Exclude private/v2
   bindings from this first harness unless their priority is separately
   proven. A locked snapshot is not an execution lease. Freeze publication
   to owner-only boundaries for the life of this experiment.
   Never install via a speculative call to `bender_native_register`:
   it first clears `native_code`. Never insert JIT results in the global
   AOT registry. Keep installed executable code and metadata alive through
   process exit, including after invalidation.
5. **Resume/fallback.** A permitted PC is an entry into *generic* native
   dispatch, not permission to jump into a specialized header using stale
   facts. Re-read the frame after anything allocating or relocating it.
   Guards return to the original unexecuted PC with slots materialized;
   preserve the normal poll, exception, debugger and GC paths. The first
   version can defer installation until the next safe boundary. A hook that
   cannot prove a committed frame is not a candidate for mid-loop attachment.
6. **Close.** Close admission/invalidate generation first. Cancel and reap
   child processes (including helpers), join any monitor, dispose undrained
   completions without dereferencing stale targets, then release owner roots
   before heap teardown. Do not `dlclose` installed code under a frame or
   the native re-entry cache. No deinit→reinit, raw save/load, migration,
   general embedding or external native extensions in this harness.
   Ordinary marshal/image restoration is a fresh process, with bytecode/AOT
   only. If serialization is admitted later, close the job lifecycle first.

### Correctness before timing

* Four routes: pure interpreter; offline AOT; JIT harness with compilation
  disabled/failed; successful JIT. Add a valid preinstalled AOT target and
  a nonmatching target so a “successful” run cannot be all fallback.
* Replay at firing polls, exits and errors: signal, original unexecuted PC,
  typed slot bits, remaining credits, final return and retirement counts.
  Cover nested fibers, allowed and disallowed nonzero PCs, debugger
  breakpoints/step, live pool/capture changes, signed zero, subnormals,
  NaN/infinities and alternate rounding modes. Reuse
  `test/native-scalar-strip.c` and `test/native-scalar-strip-view.c` where
  they supply independent oracles. Run the peer/timer service fixture.
* Force GC during snapshot, pending compile and completion; force mutation
  and AOT arrival at barriers; preserve previous attachment/cache fields on
  **every refusal**. Force close before/during/after completion, child hang
  and helper process cancellation. Verify no stale owner resolution and
  balanced roots. Exercise marshal/restore, ordinary raw state save/load
  and multi-VM use in their proper supported modes.
* Build off/on and inspect linked symbols/dependencies. An iOS-style/no-JIT
  build with the environment variable set must make zero JIT compiler,
  loader or executable-memory requests. Ordinary VM operations remain
  supported. Use the project’s emitter-off golden suite, executor-enabled
  tests, and full native matrix before scoring the first implementation.

### Measure the benefit the user actually gets

Use fresh processes and private, initially empty output directories; same
inputs, scalar-strip setting, scheduler, FP flags and telemetry per arm.
Separate (a) uninstrumented timing, (b) activation/work witnesses and
(c) per-PC replay. Include a harness-only/no-job control to measure
discovery overhead. For pi, use the existing Julia/SBCL/Node drivers and
their same 500 × 10,000 ordered terms; other workloads must retain their
documented library/algorithm differences. Verify every timed answer.

| Measurement | Boundary |
|---|---|
| Cold first result | Process launch → first correct result, including VM, lazy tool initialization, and any overlapping compilation |
| Time to native | Hot threshold crossed → snapshot/emission → spawn → child compile/link → owner wait/load/verify/install → first **actual** native entry |
| Warm kernel | After the code has actually run and compiler activity ended; use the same warm-up and timed calls for all arms |
| Total cost | Launch → exit/reap for a fixed call count. Report offline AOT build time separately; include JIT compilation in JIT totals |

Run balanced paired blocks for one call, the existing eight-call workload,
and a longer repeated workload. Report clock intervals separately when
compilation overlaps interpretation: do not add overlapping wall times.
Use measured end-to-end crossings, not the historical 109 ms figure, to
decide when compiling pays. In the simple nonoverlapping case the estimate
is `fixed compile cost / (interpreter time per call − native time per
call)`; if the denominator is not positive, do not compile for speed.
If warm JIT is slower than matched AOT, first compare emitted code, actual
entry/exit counts, library placement/indirection and scheduler settings.
If warm code matches AOT yet short jobs lose, change admission, not FP or
fairness. Only after this baseline pursue type-feedback specialization
shared with AOT/PGO, or a faster frontend.
