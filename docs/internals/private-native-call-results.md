# Real private numeric-call ABI: verified mechanism, measured regression

**AI-authored design, implementation, tests and experiment; user-directed.**
Baseline: `7bc2ed56`, including the separately verified native return-GC PC fix.

## Decision

The bounded private calling convention works: a native caller's computed double
arguments cross into a separate C leaf and its raw result reaches the caller's
arithmetic continuation. Actual linked machine code and activation controls
establish this—not merely the existence of a double-valued helper.

**It is not a throughput improvement.** In the frozen tiny-call experiment the
private path took **3.75–3.78 times as long** as the same emitted public core.
Keep `BENDER_NATIVE_PRIVATE_CALLS` **default off**, as an experimental research
path. Do not recommend it for performance or claim progress toward SBCL timing
parity. The user's better-performance objective is not achieved by this phase.

## Bounded implementation

- `tools/bytecode-private-call-verify.ben`: independent original-word eligibility
  checker. A two-PC, fixed-two-argument ADD/SUB/MUL leaf plus RETURN, or a five-PC
  caller: numeric ADDIM, PUSH2, plain CALL, numeric ADDIM, RETURN. Scratch aliases
  are checked; function/argument clobbers, unsupported flags, environments,
  constants, branches and unsupported structural metadata are refused. Hints
  and profiles never establish eligibility.
- CALL remains cold and its result dynamically typed in the generic facts.
  Separate guarded continuation facts do not assert arbitrary callees are pure
  or that a numeric result is finite.
- `tools/native-private-call.ben`: one accounting-owning core with unchanged
  public executor signature and an optional-context private wrapper. Each
  original arithmetic operation is computed once. Any numeric output, including
  NaN/Inf, is committed; ineligible nonfinite outputs disable raw caching rather
  than replaying arithmetic.
- `src/core/native_private.c` and `bender-native-private.h`: a versioned,
  thread-local, 64-entry static sidecar registry. `BenderNativeCode` and its
  public execute ABI are unchanged. Records contain executable-lifetime C
  metadata, not GC references. Same-record registration is idempotent;
  conflicting records poison that private binding. Records and capacity usage
  persist across VM init/deinit until thread exit. Configuration rereads strict
  environment value `1`; fresh threads require their own registration.
- A trampoline-local packet contains only doubles, bits, integer frame/PC
  metadata and immutable static keys. No packet pointer or unrooted heap pointer
  escapes into VM/global/TLS state. Longjmp discards the automatic packet.

The producer lazily loads the new modules only on opt-in, independently verifies
certificates, emits one public descriptor per structural identity, avoids
existing Tier-A/S1/S4 duplicates and publishes sidecars after normal descriptors.
Build, amalgamation, installed headers/tools and distribution paths are wired.

## Required VM boundaries remain

The caller's boxed state is visible before the original PUSH2 collection check.
The existing call-enter helper owns the original call poll, real callee frame
and call collection. **The unchanged chain-budget gate precedes child work.**
The leaf commits its boxed destination and stops at its original unexecuted
RETURN. Deferred return handling preserves the caller's saved CALL PC through
return collection, then retains prior native post-GC resume behavior.

After every relevant boundary, full structural checks, actual frame/stack
relationships, current debug/profile/trace/kill policy and exact boxed/raw bits
must agree before reusing the packet. Changes to copied arguments or the
returned boxed value override the cache. A source slot changed after PUSH does
not retroactively change the already-copied arguments. Refusal resumes the
current original PC—never a committed prefix, push or call.

Boxed mirrors, frames, polls and collection checks are **not eliminated**. The
new bounded public core delegates PUSH2 to the VM; its private helper performs
that push and collection while retaining raw values. Legacy Tier-B PUSH2 used
direct stores without that collection. Therefore compare private/public modes
of the **same new core**, not expanded native coverage against the old backend.
Saved PUSH PC follows this new public-core frontier, not the pure interpreter's
earlier saved entry PC. Collector-PC parity is specifically established for the
return prerequisite; do not claim every internal saved PC matches all paths.

Supported mutation includes boxed values, in-place bytecode words with the
required `bender_native_invalidate()`, flags, epochs and dynamic bindings.
Replacing an active frame's function/FuncDef or bytecode allocation extent is
outside the underlying VM's stable-local-PC precondition. Dynamic unloading of
registered static code is unsupported. Binary64 evaluation/storage and strict
FP are compile-time requirements; unsupported extended-evaluation platforms
fail the opt-in build rather than silently changing arithmetic semantics.

## Correctness evidence

- **740/740** independent certificate assertions, including exact words,
  canonical forgery, aliasing, dynamic CALL results, signed immediates and bounds.
  Tests caught and fixed a new decoder's signed-bitop rejection of legitimate
  unsigned words for negative ADDIM immediates.
- Seven immutable-input configurations: default, chain-budget 1, portable
  dispatch, non-NaN-boxed representation, no-interrupt, compile-time private kill,
  and ASan+UBSan. All passed. The sanitizer retains the known custom-stack
  `__asan_handle_no_return` warning, issue 189; no warning-clean claim.
- Real abstract finalizers observe/mutate boxed state or existing words during
  forced collection: pending argument mutation gives 15, source-only mutation
  leaves 8, child argument mutation gives 15, returned-slot mutation gives 12.
  Pre-GC observer checks prove PUSH retirement is already visible. CALL census
  follows existing post-call-enter ordering, not an invented pre-GC guarantee.
- Direct protocol adversaries verify packet bits, finite eligibility, signed
  zero, saved PCs, frame links/flags, stack bounds, trace/profile/kill guards,
  result commits and refusal with all fiber bytes/output/local PCs unchanged.
- In-place word/debug mutation uses the invalidation contract; fallback executes
  the changed operation at the current PC. Dynamic C-function effects occur
  once; wrong arity, breakpoint, trace, quantum 1/2 and autosuspend are covered.
- Post-collection test seams exercise backing-storage growth on the active
  private route, nested successful and caught-error exchanges, and an uncaught
  injected panic followed by a fresh successful call. Actual sweep finalizers
  never allocate, run the VM or longjmp. These tests do not add such a collector
  capability. Growth tests explicitly skip chain-1 and compile-kill routes;
  they are not claimed as universal VM differential coverage.
- A 20-call outer witness has four frame transitions per iteration. At budget
  64, exactly after the sixteenth exchange, the private trampoline yields at
  outer CALL+1 with counter 15, accumulator 120 and boxed result 8, before the
  next accumulation. Chain-1 observes all four frame frontiers 20 times each.
  Public PUSH exits split trampoline entries, so budget-yield counts need not
  match private mode; the budget itself remains enforced before child work.
- Normal callgraph publication/lazy attachment and actual-source packet hooks
  are covered separately from explicit descriptor/API units.
- Standalone lifecycle controls pass with native executors enabled and disabled:
  full init/deinit persistence, strict configuration, poison retention,
  independent descriptors and fresh-thread TLS isolation. No concurrent-GC claim.
- Full native integration: **157 suites, 33,501/33,501 assertions, zero skips**,
  plus compile-only examples. Private-disabled golden output: **492 cases
  byte-identical** to `7bc2ed56`. Feature-off startup and VM suite **36/36** pass.
  A staged-header compile uses only the installed-layout include directory.
- Final portability guards were added after the seven-mode generation. A probe
  proves only float-header/compile-assertion text differs, with identical source
  and test hooks; the current guarded output compiles and passes the complete
  default harness. No hidden arithmetic change was substituted.

The implementation and tests received independent strong reviews; the parent
performed central builds/execution. Reviewers did not run benchmark workloads.
Mechanical verification delegates were unavailable on their configured routes;
the parent completed those gates inline instead of treating delegation failure
as success.

### Retained integration failures

Artifacts retain the initial CALL retirement-hook attribution mistake: after
call-enter the current frame is the child, so hooks now receive the explicit
owner descriptor. Chain-1 test counters were corrected to distinguish generated
retirements from VM-executed frontier operations, and its observer now recognizes
both caller-down PC0 and caller-up PC3. An earlier no-interrupt counter failure
was not reproduced by a fresh same-object diagnostic; the exact earlier source
snapshot was unavailable, so no proven root cause is asserted. Immutable
per-matrix harness/runtime/header/generated-input copies now prevent input drift.

An artificial post-GC resize test on the pure interpreter produced three events
instead of one: that test seam violated its cached-stack assumption. No production
VM fix was made. Growth coverage was restricted to the private route that
explicitly promises pointer refresh, keeping strict event/value/raw-hook checks.
These are disclosed test-domain corrections, not grounds for loosening runtime
semantics or claiming unsupported reentrant finalizers.

## Actual linked machine proof

The exact timed Mach-O SHA-256 is
`e0906754eb0535b02bff748db5ed26883b97eee44e33eeea7c8e3b6fa9537515`.
An independent review mapped inspected words back to actual binary segments:

1. Caller prefix `fadd` at `0x100002290` leaves the computed double in `d0`,
   also stores its required boxed mirror, then passes it to private prepare
   before PUSH. Prepare stores the actual raw pair in the context.
2. Validated ARGS copies the context doubles—not re-unwrapped argument shadows—
   into the leaf's C parameters. The leaf core loads `d0/d1` and calls the
   separate raw ADD/SUB/MUL function, returning its double in `d0`.
3. Result handling writes both the boxed child destination and raw context
   result. Real return/pop/collection and revalidation remain.
4. Successful TAKE loads the context result, and the caller loads it directly
   into its post-call `fadd`. The boxed-shadow fallback is a separate path.

Comparison guards may inspect/unbox shadows for exact-bit validation; that is
not eliminated work. The public and private modes use the **same binary**, so
there is no code-size before/after win. Wrapper-only byte counts from the generic
extractor are not presented as complete core/runtime footprints. No timed test
hook symbols are linked. Mandatory mirrors, fresh matches and runtime helpers
remain visible and costly.

## Frozen same-binary experiment

[Protocol](private-native-call-measurement-protocol.md): three ordinary-source
leaves, common caller, `a=2.25`, `b=0.5`, **100,000 full calls per child**. Each
call resets one rooted fiber, passes arguments, continues through the complete
caller and leaf, checks exact numeric bits, and accumulates a checksum. One cold
attachment call plus one preflight call are outside the inner clock; process
PMU includes startup and those two calls. There are three scheduled collection
checks per call, not necessarily three actual collections.

All **18 no-clock controls** passed: exact results/checksums, FPCR0, two actual
calls and zero timed calls, cold packet hooks zero and private preflight hooks
one at each relevant source role. Timed telemetry/hooks are absent. The JSON
`raw_packet_transport` field describes requested mode, not independent proof;
activation and linked flow establish the mechanism.

One excluded warmup per mode/case and eight fixed alternating pairs per case:
**48 retained + 6 warm = 54 children**, all status zero, no retries, tuning or
outlier removal. Paired PRIVATE/PUBLIC log-geomeans; 10,000 paired bootstrap
resamples, seed 20261124, fixed global case/metric order, indices 249/9749.

| Case | Public median | Private median | Elapsed PRIVATE/PUBLIC [95% interval] |
|---|---:|---:|---|
| ADD | 18.184 ms | 68.781 ms | 3.7779 [3.7108, 3.8340] |
| SUB | 18.432 ms | 69.588 ms | 3.7647 [3.7195, 3.8073] |
| MUL | 18.612 ms | 69.854 ms | 3.7533 [3.7200, 3.7876] |

Whole-process retired-instruction ratios are **4.3153 / 4.3255 / 4.3387**;
cycle ratios **3.1722 / 3.1779 / 3.2294**. Every interval is above 1. These
startup-inclusive PMU observations are not normalized hot-loop counts.

The regression is consistent with repeated fresh proof, guard, frame and mirror
costs dwarfing a single arithmetic operation. This study does not isolate each
cost's causal contribution. It does establish that this bounded implementation
is substantially slower on these cases. No rerun or workload retuning followed.

## Audit, retention and remaining work

The independent reviewer rehashed all **47 sealed inputs**, validated all **54
raw commands/statuses/JSON/policy/oracles/PMU records**, and exactly recomputed
all **nine summaries**, including seeded intervals. The same binary, source
identities and call counts were checked for every child. Pretrial manifest SHA:
`d228dec505457801796243b747341cf5a414e710dcd176d5694c1157b61be1a2`.

[Durable evidence](private-native-call-evidence/) includes successful immutable
correctness inputs/logs, lifecycle/header/feature-off controls, portability probe,
linked flow, all raw trial records and summaries. Private scratch root:
`/tmp/bender-private-call-uWcYfs8x`; final seven-mode matrix `4mNx5LTp`.

Retain this as a **default-off, bounded experimental ABI**, not a recommended
optimization. Broader calls, environments, nested private packets, allocating
leaves, tail calls, lazy frames and amortized proof lifetimes are not implemented.
No new Bender IR, JIT or executable-memory generation was introduced. Public
native descriptor/execute ABI is unchanged. Prior frozen studies are untouched;
no new SBCL comparison or derived parity claim is justified. No push.
