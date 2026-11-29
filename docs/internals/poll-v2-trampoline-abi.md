# Proposed count-only poll v2 trampoline ABI

**AI-authored design, not implemented or approved ABI.** Evidence is archive
`4cce8193664e681aa73c86d70d939703cd22290b`. User direction selects eventual
~1 ms slices and permits a public poll redesign; it does not approve the concrete
choices below. This document resolves the missing implementation choices in
`poll-api-redesign.md:13-17,49-51` and
`time-based-quantum-adversarial-review.md:158`. Independent review and the user
choices at the end are prerequisites to implementation. No builds, tests or new
cost measurements were performed for this document.

## Scope and evidence

Step 2 introduces bound internal polling and explicit executor exit transport,
with the count default and v1 ABI intact. It does not implement request tokens,
time policy, scheduler cause propagation, already-charged continuation, or image
admission for time mode. Count-mode retries retain existing charging, including
budget-1 behavior; do not import the future continuation protocol prematurely.

Today `src/include/bender.h:1353-1354` returns an enum with no token space.
`tools/loop-executor.ben:484,550` emits that signature and publishes `*pc` in
NX_EXIT; its specialized interrupt path materializes a slot at `:592` and its
generic backedge polls at `:937`. `tools/native-region-emit.ben:51-53` has separate
publication and poll emission. `tools/native-pc0-entry.ben:65-78` emits separate
entry/resume signatures. These are module edits, not new logic in vm.c.

`src/core/native_registry.c:225-239` explicitly attaches after structural proof;
`:351-359` accepts unversioned registry entries; `:481-510` attaches only the
unique matching lazy candidate and seeds the validation epoch. Re-entry is
structural proof plus definition/descriptor and current epoch (`:211-223`), not
just a hash or registration generation. The region mask (`:347-350`) controls
entry, not every legal poll exit. Private dispatch currently selects by attached
descriptor and returns an enum through an output pointer
(`src/core/native_private.c:232-252`). The trampoline invokes either route and
chains frames (`src/core/vm.c:555-595`).

## Chosen transport: status return plus caller-owned fixed output

Choose a new symbol family; never change `BenderNativeExecutor` or append fields
to `BenderNativeCode`. New executor type, in a separately versioned header:

```
uint32_t execute_v2(BenderNativeInvocationV2 *inv, BenderNativeExitV2 *out);
```

The return is 0 for a fully written result, 1 for protocol failure; no other
value is valid. The invocation is opaque and provides checked accessors for the
fiber, definition and entry PC; it is not retained. All ordinary exits, not only
polls, use the following output. Fields are unsigned fixed-width native-endian
integers (not a file format), offsets in bytes:

| Offset | Field | Type |
|---:|---|---|
| 0 | abi (=2) | uint32_t |
| 4 | size (=80) | uint32_t |
| 8 | reason | uint32_t |
| 12 | pc | uint32_t |
| 16 | invocation_id | uint64_t |
| 24 | generation | uint64_t |
| 32 | frame_serial | uint64_t |
| 40 | descriptor_id | uint64_t |
| 48 | token_sequence | uint64_t |
| 56 | cause | uint32_t |
| 60 | flags (=0) | uint32_t |
| 64 | reserved[2] (=0) | uint64_t[2] |

Alignment is exactly 8; size is exactly 80. Use compiler-supported alignment
wrappers and static assertions for every offset/size/alignment. Refuse v2 at
build/configuration time on targets unable to express this contract; retain v1
there. No packed pointer casts or compiler enums in the wire. C calling
convention is the platform's existing BENDER_API convention, not a portable
cross-ISA ABI. No pointers cross in the output.

Reasons: VM=0, FRAME=1, POLL=2, CUSTOM_INTERRUPT=3. Cause: NONE=0,
LEGACY_INTERRUPT=1; reserve 2/3 for future separately reviewed quantum/external
semantics but reject them in step 2. VM/FRAME/CUSTOM require zero token and NONE.
POLL requires nonzero issued token and LEGACY_INTERRUPT. The count adapter must
not pretend v1's boolean identifies quantum versus external. CUSTOM preserves
an executor-defined interrupt without acquiring a poll tag.

VM/POLL/CUSTOM pc is the exact original unexecuted instruction of the bound
frame; FRAME pc is 0 of the newly pushed frame. All are instruction indices,
not addresses. No generic payload or arbitrary user signal is introduced.
The runtime derives frame pointers/definitions from verified invocation state,
not output integers. FRAME is authorized only by the existing checked native
call-enter helper, which records the target frame and a fresh frame serial.

A struct return would add platform-dependent hidden-return conventions and
larger return copies. A TLS-only cause slot would silently authenticate unrelated
legacy enum exits and complicate nesting. The explicit output plus runtime
ledger makes missing/fabricated tokens detectable without either assumption.

## Invocation, poll binding and lifetime

The trampoline owns an automatic invocation object for each executor call;
TLS holds only the current object's pointer. It records VM generation, unique
invocation id, fiber, frame offset AND never-reused frame serial, definition,
registered descriptor identity, entry epoch, and one pending exit record. IDs
are process-wide never-reused uint64 values, issued at entry, not per poll;
exhaustion refuses native entry and falls back before effects. Frame serials
are assigned on frame creation and must not be inferred from reused offsets.

Polling takes this invocation, condition, original pc and an output token.
Validate TLS top identity, current VM generation, fiber/frame serial, current
definition/descriptor and declared poll site before charging. Descriptor poll
metadata lists (pc, condition-kind) separately from region entry masks. A false
condition still validates the invocation but does not charge or issue a token.
Exactly one legacy predicate call performs accounting for a true check; no
second decrement occurs in the trampoline. On interrupt the invocation ledger
records exact frame/descriptor/pc, LEGACY_INTERRUPT and sequence 1. Further
polls or effects after EXIT are forbidden. Only one pending exit is possible
per invocation. A runtime exit helper copies the ledger identity into the caller
output; it cannot turn a custom return into POLL.

On normal return restore the previous TLS top. Before arbitrary callback,
collection/finalizer or VM reentry, suspend invocation authority; after it,
validate generation/frame/descriptor/epoch and reacquire a new invocation id
before further native effects, or publish and deopt. Nested executors push their
own contexts and cannot consume an ancestor token. Suspension and nonlocal
unwind must clear TLS before the automatic object dies: use a scoped hook in the
existing VM recovery boundary for every longjmp/frozen-stack path, restoring
the saved top only when its C activation is still live. Do not rely on a C
cleanup destructor. Active save/load is refused before overwrite for v2
invocations; this new restriction requires explicit approval below. Precise
recovery-hook coverage is an implementation review gate, not an assertion that
current recovery already provides it.

## Publication, validity and failure

Before returning, flush existing telemetry and materialize live slots, frame pc,
GC-visible state and caller `*pc` equivalent, preserving existing per-emitter
ordering. Do not retain stack-data pointers across an allocating helper. Write
output last using the runtime helper. This is owner-thread synchronous
publication: C sequencing suffices; no cross-thread release/acquire or concurrent
reader is promised. Cross-thread interrupt ordering remains v1's contract.

The trampoline poisons/zeros output before entry and verifies return status,
all constants/reserved fields, invocation identities, actual current frame/pc,
and the pending ledger. Consume a matching POLL token exactly once and retire
the invocation before turning it into the existing VM interrupt. A copied token
from another call/frame/descriptor, missing output, duplicate consumption, wrong
pc or mismatched ledger is a diagnosed fatal native ABI violation, not a guessed
quantum, transparent retry or unsafe interpreter fallback after unknown effects.
Diagnostic failure must neither allocate nor execute Bender callbacks. A stale
handle detected *before effects* instead causes published VM deopt with no poll
charge; if state has already become unverifiable, use the fatal protocol path.
These are cooperative-code correctness checks, not a machine-code sandbox.

## Versioned descriptors, registration, lazy and private routes

Introduce `BenderNativeCodeV2`, `bender_native_register_v2` and
`bender_native_registry_add_v2`. Its leading header is four uint32 fields at
0/4/8/12: abi=2, exact native sizeof, capability bits, reserved=0. Remaining
fields use native C pointer alignment: execute_v2, immutable structural metadata
matching v1, immutable poll-site metadata, and its lengths. Publish architecture
specific sizeof/offset assertions with the header; it is intentionally not a
fixed portable disk record. Unknown bits/version/size fail registration without
reading trailing fields. No reinterpretation of v1 memory is permitted.

Registration creates a runtime-owned immutable record with fresh descriptor id,
ABI kind and copied validated metadata, retaining trusted executable-lifetime
code storage. Direct and lazy routes share validation and ownership rules.
Definition attachments refer to the record, with a separately tagged ABI kind;
never call a v2 pointer as v1. Lazy snapshots search both kinds, preserve
existing ambiguity refusal, and seed caches only after full structural proof.
Registry generation is a search invalidation hint, not authority to execute.
Current means attached record identity plus structural match at current native
epoch, region permission and live debug/GC gates. Preserve all existing epoch
bumps; an output token is not a replacement for revalidation.

Private specifications receive their own versioned registration and reference
an admitted v2 descriptor record/id; private execute uses the SAME invocation
and output protocol. Unknown private/v1 specs never receive v2 invocation
capability. Private transitions record expected frame changes through checked
helpers just like public calls; otherwise deopt before effects. PC0 clones,
backend-specific executors and specialized regions all declare poll-site
metadata and use the same helpers; no exception for an apparently pure loop.

## v1 compatibility and incremental migration

Existing public structs, symbols, inline view, enum executors, registry and
private entry remain byte-for-byte compatible in count-only processes. The
runtime discriminates registration families, runs v1 through the old trampoline
path and never accepts its enum as authenticated POLL. New static artifacts
have hard v2 symbol references: old runtimes fail link. Dynamic v2 artifacts
require those symbols under eager linking; no pre-constructor rejection claim
is made. Rebuild in-tree generators and fixtures when opting into v2; no shim
can authenticate a precompiled v1 inline poll. Mixed v1/v2 count execution is
allowed and tested. Time mode stays unavailable process-wide; future admission
work must solve unknown images and constructors before enabling it. Metadata
checks here are not an immutable-file loader protocol.

## Cost and acceptance obligations

`poll-call-cost-measurement.md:5-20` (commit `817f1f017`) finds existing default
native calls already out of line in spectralnorm/nbody/fannkuch; it does not
measure this validation. Its contaminated mandelbrot 1.22 ns/estimated-poll
comparison confounds entry splitting and has a ratio CI including slowdown.
Do not use it as a v2 overhead prediction or prove no regression from call count.

Chosen design: one out-of-line check per true poll, TLS lookup plus identity/PC
checks and existing predicate. No allocation, lock, ID issuance or clock read per
poll. **Unmeasured estimates:** several extra loads/comparisons, potentially a
TLS resolver and metadata search; actual instructions depend on ABI/compiler.
Per executor entry: ID issuance, invocation setup and output initialization;
per exit: 80 output bytes written/checked, ledger comparison and TLS restoration.
POLL additionally writes/consumes one bounded ledger record; no heap token.
A separate checked poll-site bitmap can make PC admission O(1). These costs
can regress versus v1 and are not accepted as neutral. Measure instructions per
poll with consumed results and identical compiler/linking plus whole workloads;
report entry/exit separately. If the required nonregression gate fails, stop and
review alternatives rather than silently add a borrowed-counter fast path.

Implementation acceptance includes count 1/2/200, external-priority and false
polls, all emitter frame/pc/slot traces, callback/GC/longjmp/private/FRAME paths,
stale and forged tokens, old compiled v1 coexistence, and no-interrupt builds.
Run the requested differential counter matrix, overhead and all runtime gates
before any implementation lands. This documentation commit establishes none
of that execution evidence.

## Explicit decisions requiring user approval

1. New public executor signature, exact 80-byte output layout/status/reasons,
   native-endian/alignment requirement and separate header/symbol family.
2. Separate v2 descriptor/direct/lazy/private registration ABI, runtime-owned
   metadata and executable-lifetime code requirement; no in-place v1 extension.
3. Fatal diagnostic for malformed/post-effect stale exits instead of attempting
   recovery; pre-effect stale checks deopt without charging.
4. Release-build refusal of active save/load with v2 execution, including the
   legacy void API (proposed diagnosed fatal refusal before copying), and
   mandatory callback suspension/reacquisition of invocation authority.
5. Preserve v1 compiled executors only in count mode, require rebuild for v2,
   require hard new symbols, and defer all time-mode/image admission work.
6. Unsupported exact-layout targets remain v1 count-only, rather than introducing
   a second v2 wire layout. Performance nonregression remains a measured gate,
   not waived by approval of the ABI.

These are proposed choices, not delegated permission to change public behavior.
