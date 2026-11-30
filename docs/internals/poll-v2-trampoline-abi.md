# Proposed count-only poll v2 trampoline ABI — revised recovery contract

**AI-authored design; not implemented and not an approved public ABI.** User direction selects an eventual approximately 1 ms timeslice and permits poll API redesign; it does not approve the concrete decisions in section 10. This revision replaces the proposal associated with commit `9ba90353a`. Inspection used a fresh isolated `git archive HEAD` tree, HEAD `a10159ed2860b991c062f806630a2e31cd9df745`. All source citations below refer to that snapshot, not to the older line numbers in the context documents. No code, builds, tests or measurements accompany this document.

## 1. Scope, existing behavior and non-goals

This is a separate executor ABI with bound, out-of-line, count-only polls and explicit exit transport. v1 remains unchanged, and mixed v1/v2 execution is count-only. Time mode is unavailable process-wide in this step. There is no request/ack migration, clock sampling, scheduler cause propagation or already-charged continuation. Existing count-mode retry charging, including budget 1, is retained rather than importing a future continuation protocol.

Existing facts relevant to this design:

* The public executor returns an enum and takes `(fiber, definition, pc-pointer)`; its descriptor has no version header (`src/include/bender.h:1353-1377`). FRAME means a new real frame at PC 0, and consumers must reload stack, PC and function (`src/include/bender.h:1349-1352`).
* The native trampoline selects private or public execution and chains frames, including a collection seam and epoch/region re-gating (`src/core/vm.c:555-595`). Current native interrupt results become the VM interrupt signal (`src/core/vm.c:243-260`).
* The legacy predicate short-circuits external suspension before count decrement; no-interrupt builds return false (`src/core/vm.c:270-280`). The old room/consume API supports batching (`src/core/vm.c:293-309`). New v2 has neither a live counter view nor room/consume.
* Structural matching, verification and current-epoch identity remain necessary, not just registry IDs (`src/core/native_registry.c:195-223`). Direct attach proves structure (`:226-240`); lazy attach refuses ambiguity and seeds the proof cache (`:481-510`). Region permission is an entry mask, not a list of poll sites (`:347-350`).
* The current internal scaffold is explicitly unbound, does not authenticate tokens and must not be used by executors (`src/core/native_poll_v2.h:43-51`); its check ignores fiber/descriptor (`src/core/native_poll_v2.c:22-43`). It is not this public ABI.

Every rule below is a proposed requirement, unless identified as an existing fact with a source citation. These checks govern cooperative native code, not hostile machine code or memory corruption.

## 2. Installed API, types and exact signatures

Install a new `<bender-native-v2.h>` alongside, not inside or in place of, v1. It includes `<bender.h>` and `<stdint.h>`, uses existing `BENDER_API` linkage, the platform C calling convention, and C/C++ linkage guards. It defines ABI major 2. It does not install the internal scaffold header. Rename the internal experimental symbols on implementation to avoid collision; no compatibility promise is made for that internal header (`src/core/native_poll_v2.h:1-5`). No public struct is extended, including `BenderNativeCode`, `BenderTryState`, `BenderFiber`, `BenderStackFrame` or `BenderFuncDef`. v2 attachments, frame serials, try records and parked authority live in runtime sidecars.

The AI-authored environment-count refinement in §3 consumes the descriptor's offset-12 reserved word; it changes no signature, pointer offset, size or alignment. It retains ABI major 2 and registration marker value 2: the installed header defines that major and marker (`src/include/bender-native-v2.h:11,58-59`; `src/core/native_registry_v2.c:177-182`). The marker identifies the family, **not closure support**. An old runtime rejects nonzero offset-12 values before copying metadata (`src/core/native_registry_v2.c:55-57`), so callers must handle ERROR for environment-bearing descriptors; zero-environment artifacts remain layout-compatible. No other reserved field gains meaning.

The following declarations are normative proposed C signatures (not implementation):

```c
typedef struct BenderNativeInvocationV2 BenderNativeInvocationV2;
typedef uint32_t (*BenderNativeExecutorV2)(BenderNativeInvocationV2 *,
                                         BenderNativeExitV2 *);
BENDER_API uint32_t bender_native_v2_open(BenderNativeInvocationV2 *inv,
                                         BenderNativeHandleV2 *out);
BENDER_API uint32_t bender_native_v2_check(BenderNativeHandleV2 handle,
    uint32_t condition_kind, int condition, uint32_t pc,
    BenderNativeTokenV2 *out);
BENDER_API uint32_t bender_native_v2_poll(BenderNativeInvocationV2 *inv,
    uint32_t condition_kind, int condition, uint32_t pc,
    BenderNativeTokenV2 *out);
BENDER_API uint32_t bender_native_v2_view(BenderNativeInvocationV2 *inv,
                                         BenderNativeViewV2 *out);
BENDER_API uint32_t bender_native_v2_exit(BenderNativeInvocationV2 *inv,
    uint32_t reason, uint32_t pc, const BenderNativeTokenV2 *token,
    BenderNativeExitV2 *out);
BENDER_API uint32_t bender_native_v2_call_enter(BenderNativeInvocationV2 *inv,
    Bender callee, int32_t argc, uint32_t call_pc);
BENDER_API uint32_t bender_native_v2_suspend(BenderNativeInvocationV2 *inv,
    uint32_t pc, BenderNativeSuspendV2 *out);
BENDER_API uint32_t bender_native_v2_resume(BenderNativeSuspendV2 cookie,
    BenderNativeHandleV2 *out);
BENDER_API uint32_t bender_native_register_v2(BenderFunction *function,
    const BenderNativeCodeV2 *code, uint64_t *descriptor_id);
BENDER_API uint32_t bender_native_registry_add_v2(const BenderNativeCodeV2 *code,
    uint64_t *descriptor_id);
BENDER_API uint32_t bender_native_private_register_v2(
    const BenderNativePrivateSpecV2 *spec, uint64_t *private_id);
```

Types are defined before use in the installed header. Apart from explicitly named status families below, `uint32_t` functions return OK=0, STALE=1, ERROR=2, UNAVAILABLE=3. Registration returns OK or ERROR/UNAVAILABLE, never STALE. Executor returns 0 only after one complete exit; return 1 means fatal protocol failure; all other returns are fatal. No C enum is embedded in public records.

Value records, in member order:

* `BenderNativeHandleV2`: five `uint64_t`: `vm_id, generation, owner_id, invocation_id, activation_id`. Size 40, alignment 8. All-zero is invalid. IDs have meaning only in this process lineage.
* `BenderNativeTokenV2`: six `uint64_t`: `invocation_id, generation, frame_serial, descriptor_id, sequence, activation_id`. Size 48, alignment 8; sequence is 1 for this one-pending-token protocol. Zero record means no token. The ledger, not these bytes, supplies authority.
* `BenderNativeSuspendV2`: three `uint64_t`: `vm_id, activation_id, suspension_id`. Size 24, alignment 8. Opaque value, single-use; not a C-stack pointer.
* `BenderNativeViewV2`: native C fields `BenderFiber *fiber; BenderFuncDef *definition; uint32_t entry_pc; uint32_t reserved; uint64_t frame_serial; uint64_t descriptor_id;`. Reserved is zero. This is a borrowed observation, not a poll view; no live counter or VM address is exposed. It is invalid after any suspension, allocating operation, call-enter or exit. The fiber/definition references confer no independent mutation permission.

`BenderNativeExitV2` is fixed native-endian layout: alignment exactly 8, size exactly 80. Fields: offset 0 `uint32_t abi` (=2), 4 `size` (=80), 8 `reason`, 12 `pc`; offsets 16/24/32/40/48 are `uint64_t invocation_id, generation, frame_serial, descriptor_id, token_sequence`; offsets 56/60 are `uint32_t cause, flags`; offset 64 is `uint64_t reserved[2]`. Flags and reserved are zero. Reasons: VM=0, FRAME=1, POLL=2, CUSTOM_INTERRUPT=3. Causes: NONE=0, LEGACY_INTERRUPT=1; reject all others. QUANTUM/EXTERNAL are not admitted by this count-only version. VM/FRAME/CUSTOM have zero token_sequence and NONE; POLL has sequence 1 and LEGACY_INTERRUPT. Static assertions cover every offset, size and alignment. Unsupported targets refuse v2 at build/configuration time and keep v1 count-only. No packed pointer casts or portable disk-format claim.

### Value handle versus invocation pointer

The public value-handle direction in `docs/internals/poll-api-redesign.md:34-51` is retained: `check` resolves TLS and compares all five handle integers before touching bound execution state. The executor receives an opaque *temporary identity pointer*, not a VM/counter pointer. `open`, `poll`, `view` and `exit` compare that pointer with the current runtime top **before dereferencing it**. `poll` is exactly open/resolve plus the same check operation, not a second decrement. The pointer cannot be retained or accessed as a struct. Copies of handles carry no lifetime pin and cannot resolve in another owner, activation or generation. This revision supersedes the earlier proposed public names/layouts; the internal scaffold's output behavior is not inherited.

### Output and failure rules

Every output argument must point to a writable full object of its declared type; arbitrary/dangling non-NULL memory is outside C's contract. Null required output returns ERROR, without charging or changing authority. A supplied output is completely zeroed first on every ordinary API result, including invalid/null invocation, malformed input, STALE, false conditions and registration failure. `view` uses zero-initialized native fields. Optional registration ID output may be NULL; other outputs are required. An exit token argument is required only for POLL, must be NULL for other reasons, and is read only after validating invocation and reason. This is not a version/size-negotiated output buffer API: there is no caller-supplied short buffer to inspect.

`check`/`poll` statuses: CONTINUE=0, EXIT=1, STALE=2, ERROR=3. False means `condition == 0`; any nonzero is true. Invalid kind/PC, null token output or non-current invocation is ERROR; a well-shaped handle with mismatching identity is STALE. Both leave accounting untouched. Valid false polls perform full identity, metadata and state validation but do not charge or issue a token. A valid true poll calls the existing predicate exactly once; CONTINUE has zero token, EXIT returns the exact ledger token. No helper allocates, collects, calls user code, obtains registry locks, switches stacks or formats diagnostics in check/open/view/exit/resume failure paths. They are not async-signal-handler APIs. A false poll after pending EXIT is an error, not an escape from the terminal phase.

Pre-effect STALE may transition a verified still-live, RUNNING TLS-top activation to DEOPT_ONLY for published VM deopt via its exit helper, even when it has no current invocation ID. The helper verifies the actually committed frame and PC and emits the activation's saved last-issued identity, never the stale handle or a newly minted identity. An abandoned/frozen or otherwise unverified activation cannot use this escape hatch. Unverifiable state, post-effect misuse, executor error return, missing output or unmatched exit is a nonallocating fatal ABI diagnostic. ERROR from a helper never licenses continuing effects.

### Conditions and no-interrupt builds

Condition kinds: CALL=1 (unexecuted call checkpoint), BACKEDGE=2 (unexecuted branch checkpoint with supplied branch-taken condition), EXPLICIT=3 (declared explicit pre-effect checkpoint). No other kinds; metadata declares each `(pc, kind)` independently of entry permissions. EXPLICIT is not permission to insert or omit conceptual polls when migrating a generator: differential count traces must prove equivalence. Every conceptual poll is checked individually, including false conditions; no v2 batching or borrowed-counter fast path.

Proposed no-interrupt protocol: keep *all* authority, metadata and output validation. A valid poll always returns CONTINUE with zero token and does not read external suspension or change count. Thus POLL exits are impossible; fabricated ones remain fatal. CUSTOM_INTERRUPT remains an explicit custom executor exit, not a poll. This chooses validation rather than compiling out the public v2 call; it requires user approval. v1's compiled-out behavior is unchanged (`src/core/vm.c:274-280`).

## 3. Descriptors, capabilities and immutable registration

### AI-implemented increment 2a: admission only

Increment 2a installs the value/descriptor types and registration symbols, copies
and fully verifies metadata before assigning a fresh process-local ID, and
supports private record registration and prospective lazy candidate proofs.
Increment 2b-i adds GC-safe direct registration attachment and the environment
count below. Lazy attachment, epoch execution caches, invocation and execution
APIs remain deferred. Direct v2 registration refuses an existing v1 attachment
with CONFLICT=4, zeroes the optional ID, and leaves v1 untouched. There is no
public detach API. Attachments are definition-scoped, as v1 stores native_code
on the definition (`src/core/native_registry.c:226-235`), and contain a weak
funcdef key plus a process-long immutable record. The function's normal GC edge
keeps the definition alive; the attachment does not root either object or any
environment. Definition destruction removes the sidecar before address reuse
(`src/core/gc_sweep.c`, BENDER_MEMORY_FUNCDEF), including VM teardown. An
internal destruction hook supplies detached-state tests. Marshal/image data
never includes the sidecar: a newly loaded definition starts unattached and
requires fresh explicit registration. Every attachment observation reruns full
live structural and symbolmap verification; there is no execution lease or
cached environment authority. Generated code must still use the per-instance
validity, captured-slot bound and backing-storage guards below before access.
V1 registration remains untouched: if it subsequently sets native_code, the
next v2 attachment observation discards the sidecar. Before 2c emitter migration,
reverse-family exclusion must either make v1 registration refuse an existing
v2 sidecar or route each definition's registration to exactly one family.
No v2 executor runs in this increment. No v2 executor is dispatched in 2a; existing v1 paths are
unchanged. The internal candidate query refuses an existing v1 attachment or
matching/ambiguous/poisoned v1 registry snapshot and refuses multiple v2 matches.
It is prospective evidence only, not an atomic execution lease. Registration
failure is ERROR=2 (including unsupported closure metadata); unsupported runtime
builds return UNAVAILABLE=3. ID outputs are optional and zeroed on failure.

The normative CALL predicate is exactly `JOP_CALL`, `JOP_TAILCALL`, `JOP_CALL_K`,
`JOP_CALL_I`, and `JOP_CALL_1`. Sources: `src/core/vm.c:2959-2961,3071-3073`
and `src/core/vm_superops.h:70-79,105-114` (the superinstruction fallback skips
the base CALL poll, so there is one charge, not two).
The normative BACKEDGE predicate is `JOP_JUMP` with signed DS <= 0, and
`JOP_JUMP_IF`, `JOP_JUMP_IF_NOT`, `JOP_JUMP_IF_NIL`, `JOP_JUMP_IF_NOT_NIL`
with signed ES <= 0, charging only when taken. Thus target **<= pc**, not
strictly less, admits self-loops. Sources: `src/core/vm.c:2734-2780`;
corroboration: `src/core/native_predicates.c:82-91,117-131`.
Forward branches are not BACKEDGE sites. `JOP_RESUME` polls at
`src/core/vm.c:3134-3137` but remains structurally inadmissible, as in v1's
allowlist (`src/core/native_registry.c:131-189`); it is not a v2 CALL kind.

### Environment metadata refinement (specified, not implemented)

The installed 2a implementation refuses LOAD_UPVALUE/SET_UPVALUE and nonzero live environments_length/defs_length (`src/core/native_registry_v2.c:76-79,96-98`). The following specification replaces the missing environment-count contract, not those implementation guards in this doc-only change. Source citations in this refinement and the §2 compatibility paragraph refer to registration commit `7eeb81d44`; the original design's other citations retain their snapshot scope.

**Minimal metadata:** add only `uint32_t environments_length`, the number of environment entries in a function instance, at offset 12. Per-instruction environment index B and captured-slot index C are already part of each copied instruction word: the interpreter decodes both for LOAD_UPVALUE and SET_UPVALUE (`src/core/vm.c:2862-2864,2880-2882`). Do not add a redundant per-instruction index array, an array of environment slot lengths, live `BenderFuncEnv *` pointers, or a copy of the funcdef's `environments` table. `bender_verify` uses only the environment count: it rejects counts above 256 and checks B against that count, deliberately leaving C to runtime checks because parent funcdefs are unavailable (`src/core/bytecode.c:170,241-247`). Thus these extra arrays are not needed to run that verifier unchanged.

The funcdef table is inheritance routing, not an environment-size table: CLOSURE reads each child `fd->environments[i]`, captures the current frame for -1 or an index beyond the parent's environment count, otherwise inherits the parent's `func->envs[inherit]` (`src/core/vm.c:2903-2923`). Upvalue execution instead selects `func->envs[B]`, checks its length/validity, and selects stack-backed versus detached storage (`src/core/vm.c:2865-2875,2883-2892`). This descriptor therefore makes **no claim about inheritance routing or captured values**. Equal counts plus equal instruction words are the complete static environment shape it claims; different inheritance tables may legitimately share that shape. Native code must load the current instance's environment and retain equivalent per-instance validity, C-bound and backing-storage guards before access; count equality is not proof of those properties. No environment pointer, slot length, storage address or captured value may be inferred from registration or cached across invalidating seams.

**Validation/copy:** require `0 <= environments_length <= 256` (unsigned representation rejects values above 256, including converted negatives). Validate before conversion to the live signed count type; zero is valid even for code with no upvalue instructions. Copy the scalar with the descriptor snapshot into the immutable record, with no additional allocation or borrowed table lifetime. Populate the zero-initialized synthetic `BenderFuncDef.environments_length` with the copied count, keep its environments pointer NULL and defs_length zero, and run `bender_verify` unchanged against copied words and the other copied fields. The current record creation already snapshots scalars, copies arrays, and constructs a synthetic definition, but leaves its environment count zero (`src/core/native_registry_v2.c:112-158`); the future v2 structural gate must compare the count explicitly rather than depend on the v1 adapter, whose count check only enforces a range (`src/core/native_registry.c:93-104`). Failure remains ERROR with no admitted ID. The 64 MiB metadata cap and overflow checks remain unchanged; this scalar replaces existing storage rather than adding bytes.

**Attach binding (2b):** direct registration proof, lazy candidate proof, direct/lazy attachment and every current-epoch structural re-proof must require the live definition's signed count to be in 0..256 and **exactly equal** to the immutable descriptor count, together with the existing exact words/scalars/constants proof. Compare the full count even when some entries are unused by the words; never accept merely `B < live_count` or a larger descriptor count. A mismatch refuses attachment/entry, invalidates the sidecar proof, and falls back to the interpreter before effects. First-pair verification must still run the unchanged verifier against the live definition; a cached copied-word proof does not replace live symbolmap verification (the current full/proven-word split is `src/core/native_registry.c:195-203`). Keep GC-safe definition binding and epoch invalidation; this does not bind a descriptor to one closure instance or pin any environment. Tests for implementation must include count mismatch in either direction (including unused entries), 0/256/257 boundaries, invalid B with otherwise valid words, post-registration source mutation, live-count mutation/re-proof, and different instances with different captured values/storage.

This is a pure reserved-layout/proof detail within the approved major-2 decisions, with **no new user decision**. It does not independently admit CLOSURE construction, nested defs, NEEDSENV or unrestricted SET_UPVALUE behavior: retain the other opcode/captured-state/flag gates until separately reviewed emitter migration. In particular the existing v1 proof restricts SET_UPVALUE to its captured-state special case (`src/core/native_registry.c:136-145`) and refuses defs/NEEDSENV (`src/core/native_registry.c:102-104`); adding a verifier count must not silently broaden those policies.

`BenderNativeCodeV2` has exactly these fields in this order, with native pointer alignment:

```
uint32_t abi, size, capabilities, environments_length;
BenderNativeExecutorV2 execute;
const uint32_t *words;
const BenderNativeConstant *constants;
const uint64_t *region_mask;
const uint64_t *known_capture_mask;
const BenderNativePollSiteV2 *poll_sites;
int32_t length, slotcount, arity, min_arity, max_arity, flags;
int32_t constants_length, region_mask_words;
uint32_t shift_boundary_contract, poll_sites_length;
```

`BenderNativePollSiteV2` is three uint32 fields `pc, kind, reserved` (size 12, alignment 4). Descriptor header abi=2, size=exact platform `sizeof`, environments_length=0..256. On the supported 64-bit layout, environments_length replaces reserved at offset 12; descriptor size stays 104 and alignment 8, execute stays at 16 and all remaining offsets stay unchanged. The installed assertions currently fix those values (`src/include/bender-native-v2.h:70-71,92,100-122`); implementation must replace the reserved-offset assertion with an environments_length-offset assertion, not append a field. Poll-site reserved remains zero. Capability bits: BOUND_POLL=1 mandatory, CHECKED_FRAME=2 permits call-enter/FRAME, CALLBACK=4 permits suspend/resume and allocating/callback helpers, PRIVATE=8 permits private registration. No other bits; reject unknown bits before inspecting trailing fields. A capability advertises an enforceable permission, not proof that machine code obeys it. Native header assertions publish descriptor and view offsets/size for each supported target; no variable-tail descriptor negotiation in major 2.

Limits: `1 <= length <= 1048576`, `1 <= slotcount <= 65535`, `0 <= constants_length <= 1048576`, `0 <= arity <= 65535`, `0 <= min_arity <= arity`, and `min_arity <= max_arity <= 65535`. Descriptors requiring values outside these admission limits remain interpreted. `flags` must match the definition exactly and may contain only `BENDER_NATIVE_V2_FUNC_FLAGS_MASK = 0x7fffffff`; bit 31 is rejected. This admits the currently defined tag and flag bit positions (`src/include/bender.h:1288-1330`), not every associated native behavior: the existing structural restrictions, including rejection of unsupported vararg/environment/structarg/named-argument shapes, remain additional gates (`src/core/native_registry.c:100-104`). New flag semantics require a separately reviewed major-2 contract revision or new major, not automatic admission. `shift_boundary_contract` admits 0, 1 or 2 with the existing semantic meaning (`src/include/bender.h:1370-1375`).

`region_mask_words == ceil(length/64)`; both masks contain exactly that many words, with zero unused high bits; masks are required even if all zero. `poll_sites_length <= 3 * length`; required pointer unless length is zero; sorted strictly by `(pc,kind)`, no duplicates, PC in range, reserved zero, kind 1..3. Check CALL/BACKEDGE against decoded opcode/control-flow shape; EXPLICIT requires a verifier-admitted instruction boundary. Regions need not include poll PCs. Constants admit only NUMBER (exact double bits), BOOLEAN (number exactly 0 or 1), NIL (number zero), or OPAQUE type 100 (number zero, live pool load); no other types. This narrows boolean encoding while preserving the existing matching model of number bit comparison, boolean/nil and opaque loads (`src/core/native_registry.c:112-129`). Reject null execute/words, null constants when count is positive, invalid constants, inconsistent arity/flags, arithmetic overflow, metadata total greater than 64 MiB, unreadable-object obligations violated by the caller, or bytecode verification failure. Copy lengths only after checked multiplication/addition; run the full structural verifier against copied metadata before publishing. Metadata contains no GC-owned pointers; constants retain the existing numeric/type-only representation (`src/include/bender.h:1355-1362`). Never trust a hash instead of structure.

Registration returns a fresh record ID. Each successful call creates a runtime-owned immutable copy and descriptor ID; there is no deduplication of identities. Direct registration changes attachment only after success; failed registration leaves old attachment unchanged. Lazy lookup considers v1 and v2, preserves ambiguity refusal across both families, and attaches only after full structural proof. Attachments have separate ABI tags and current-epoch caches in sidecars. No v2 pointer is invoked as v1. All current invalidation/region/debug/GC gates remain required, including re-proof after collection (`src/core/vm.c:575-595`).

`BenderNativePrivateSpecV2` fields: `uint32_t abi,size,capabilities,reserved; uint64_t descriptor_id; BenderNativeExecutorV2 execute;`. ABI/size exact; capabilities must equal PRIVATE=8 and reserved=0. It references an already-admitted record with PRIVATE permission. The supplied private execute uses exactly that descriptor's structural/poll metadata and the same invocation/output protocol, with a separate private registration ID used only for dispatch selection. No unversioned private spec gets authority. Specialized/PC0/backend paths follow the same binding, checked-call and terminal-phase rules; no pure-loop exemption.

Copied metadata does **not** pin executable code. The caller must retain execute pointers, their owning DSO and all transitive called native code until process exit; no unregister/unload API is offered. Registration neither calls a loader nor promises automatic pinning. This explicitly preserves the existing executable-lifetime obligation (`src/include/bender.h:1378-1381`) while removing metadata lifetime burden only after a successful copy. Installing a header or copying a function pointer is not loader admission proof.

## 4. Ledger, publication and FRAME identities

A runtime-owned activation sidecar, allocated before executor entry, records VM incarnation/generation/owner, activation identity, invocation identity, frame offset **and** never-reused frame serial, definition, admitted descriptor record, epoch, entry PC and pending ledger. The automatic invocation object is just a pointer-identity facade; TLS top refers to the activation, and recovery never dereferences a dead automatic object.

Activation phases: READY -> PENDING -> CONSUMED -> RETIRED for POLL; READY -> RETURNED -> RETIRED for VM/CUSTOM; READY -> FRAME_READY -> RETURNED -> RETIRED for FRAME; and READY -> SUSPENDED -> READY on successful resume. A verified pre-effect stale state or failed resume of a verified live activation enters DEOPT_ONLY, which permits only checked VM exit -> RETURNED -> RETIRED. Suspension is allowed only from READY. Unwind can transition any nonretired phase to ABANDONED (pending -> CANCELLED exactly once). State and terminal outcome remain in the sidecar until all try/cookie references are detached; pointer reuse cannot revive authority.

Before *any* true poll, generated code must flush telemetry that might allocate/callback, materialize every live GC-visible slot and exact original unexecuted frame PC, and drop cached stack-data pointers. Publication that may allocate must occur under suspension **before** the poll, followed by resume and complete revalidation. The check itself cannot allocate. On EXIT, only nonallocating stores of already-materialized state, bounded telemetry with no callbacks, the exit helper, and C return are legal. No allocation, collection, callback, nested VM entry, frame push/pop, other poll or suspension after pending creation. This deliberately chooses the prohibition alternative: a pending token is never rekeyed, never parked and never preserved across a callback. There is no contradictory post-poll allocating materialization requirement.

The ledger records origin activation/invocation/generation/frame serial/descriptor/PC/cause/sequence. `exit(POLL)` copies it and does not consume it. The trampoline checks exact output constants, ledger identity, actual frame and committed PC, consumes exactly once and retires the activation before returning the existing VM interrupt. A copied/fabricated/wrong-PC token, duplicate result, or nonzero token on another reason is fatal. VM/CUSTOM/FRAME combined with pending is fatal, not precedence selection, implicit cancellation or VM fallback. A real nonlocal unwind may cancel pending only if it actually abandons that activation; callback-local catch does not authorize cancellation. An OS asynchronous unwind into arbitrary code is outside this cooperative protocol.

For VM/CUSTOM/POLL output identity is the origin invocation and origin frame/descriptor, PC is that frame's exact unexecuted instruction. CUSTOM is legal only from READY; custom has NONE and no token and is never authenticated as a poll. VM is legal from READY or DEOPT_ONLY. In DEOPT_ONLY the output uses the sidecar's last-issued invocation ID and its associated generation, plus the actually committed frame serial, descriptor and PC; no ID is minted for deopt. The exit helper validates the live RUNNING TLS-top activation, saved identity and actual committed frame/PC; after executor return the trampoline verifies the corresponding top sidecar and exit record against that saved identity and the still-actual committed frame/PC. It accepts only VM, retires the activation and returns control to the VM. DEOPT_ONLY grants no poll, view or effect authority; the saved identity is exit correlation only.

For FRAME, checked `call_enter` first validates READY, CHECKED_FRAME, exact declared call PC, argument/stack publication, callee and call semantics. It reserves the target frame serial before effects and uses the existing all-or-nothing call-enter semantics as the behavioral reference (`src/include/bender.h:1439-1456`). A successful enter makes origin activation FRAME_READY: only FRAME exit is legal. It records **both** origin `(invocation_id, generation, origin frame_serial, origin descriptor_id, call_pc)` and target `(frame_serial, definition, attached descriptor_id-or-zero, pc=0)` in a transition ledger. A target without native attachment is legal and has descriptor ID zero; interpreter takes over.

FRAME output retains **origin** invocation_id/generation but its frame_serial/descriptor_id/pc are **target** values. Trampoline validates the origin against its saved activation and transition ledger, not against the output frame fields or the now-current frame as if it were still origin. It validates target against the actual current frame, consumes the transition, retires origin, and creates a fresh invocation if target native entry is allowed. Output token_sequence=0 and cause=NONE. No further origin polling, view access or VM/CUSTOM exit after successful call-enter. Failed pre-effect enter leaves READY with no transition and allows VM exit at original call PC; exhaustion is handled before push. A call helper's collection/reentry seam must use the suspension/recovery hooks below before installing FRAME_READY.

## 5. Exact recovery design without changing public try state

Existing `BenderTryState` contains a fixed set of old registers and an embedded jmp_buf (`src/include/bender.h:1833-1845`); the public macro calls `bender_try_init` then setjmp directly (`:2564-2570`). Appending a saved pointer would corrupt stack-allocated old clients. Choose a **runtime side-stack**, not a new try family. This requires user approval as a concrete ABI-preserving runtime policy, but no new public try ABI.

### Side records and hooks

Each owner has a running recovery chain plus parked chains keyed by `(VM incarnation, fiber lifetime serial)` or host activation serial. A try record is keyed by `&state->buf`, an internal nonreused try serial, stack depth and owning stack activation. It contains the previous try record and a watermark of activation/cookie identities with their phases; not merely an unchecked saved top pointer. Allocate/reserve a side record *before* changing legacy registers in `bender_try_init`; failure is a nonallocating fatal resource diagnostic, not a panic to a not-yet-installed target. While no v2 execution exists the implementation may elide empty watermark storage, but must still know all live recovery boundaries that enclose later v2 entry. Balanced `bender_restore` removes exactly the matching top record on both normal and catch paths; incorrect nesting is fatal under v2. No return from a try scope without restore is supported.

Exact internal hooks to introduce in a separate recovery module:

* `native_v2_try_push(state)` at the start of `bender_try_init`, before `src/core/vm.c:3630-3638`; `native_v2_try_pop(state)` before restoring registers at `:3642-3647`.
* `native_v2_unwind_to(signal_buf)` in `bender_signalv`, **after** the existing GC-boundary fatal guard (`src/core/capi.c:73-76`) and after coercion/message work, immediately before the longjmp at `:95-99`. If there is no return register, retire the running chain before top-level termination (`:100-103`). Panic funnels through signal (`:106-108`). The hook performs no allocation, code callbacks or register restoration.
* `native_v2_park(fiber-or-host)` and `native_v2_load(fiber-or-host)` paired with every `bender_vmregs_save/load` and base equivalent (`src/core/vm.c:3657-3690`). Save detaches the running chain, marks it FROZEN and stores only sidecar identities in the party's private sidecar. Load requires the matching stack activation and exclusive owner, marks that chain RUNNING and installs its try chain. No frozen chain is left in TLS while another party runs.
* `native_v2_stack_retire(fiber)` before a mapping can be reused/retired after normal completion (`src/core/vm.c:3994-3998`), and on every fiber reset/destruction path in implementation. Retire all cookies/activations/try records for that stack incarnation before reuse. An implementation audit must enumerate those creation/reset/free sites, not infer death from a frame offset.
* Trampoline entry/normal exit push/pop activation records; every arbitrary callback, allocating helper that can collect/finalize, and nested VM entry is bracketed by `suspend`/`resume`. Instrument *before* potentially panicking argument preparation, not just immediately before invoking the callback.

These are precise hook obligations, not claims that existing code has them.

### Suspension cookie and live activation

A live activation is one whose C executor call has not returned or been crossed by a real longjmp, and whose stack incarnation still exists. It can be RUNNING or FROZEN and in a nonretired phase; only RUNNING READY TLS top has poll authority. `suspend(inv, pc)` requires READY/CALLBACK and fully committed state; it removes authority, records SUSPENDED, invalidates the invocation ID for authority while retaining that last-issued ID and its generation in the sidecar for exit correlation, and returns a single-use cookie bound to activation and suspension serial. Ancestors stay linked but none becomes implicitly active merely because a child suspends. Nested executors receive their own activations. Callback-local try push captures the suspended ancestor and live cookies in its watermark.

`resume(cookie)` first validates owner, running stack incarnation, single-use suspension serial and live activation. Only then compare actual VM, fiber/frame serial, definition/descriptor and current epoch, rerunning structural/region/debug/GC checks as needed. Success mints a fresh invocation ID, marks READY, updates the facade binding and returns a new value handle; old handles are STALE. Failure before effects for a verified live RUNNING TLS-top activation consumes the cookie and enters DEOPT_ONLY without native authority; caller must return via checked VM exit using fully published actual state and the saved last-issued identity. No retry with old cached registers. A cookie for ABANDONED, RETIRED, wrong-stack or FROZEN activation is rejected and never installs a top or permits this escape; unverifiable state is fatal. Exhaustion at resume does not return authority; see section 7.

At signal, locate the exact running try record by current signal_buf and stack incarnation. Cancel/abandon only activations, cookies and deeper try records created after that target watermark which longjmp crosses. Preserve live ancestor suspended activations/cookies captured by the target; do not globally clear TLS or mint new authority in the hook. Preserve valid READY authority at a target inside that same activation only if no suspension boundary was crossed and its committed state remains verifiable. On catch, `restore` pops the target and recomputes the running top from surviving live phases, never blindly reinstalls a saved pointer. Suspended ancestors remain suspended until their explicit resume. Stale watermark entries are ignored only when recorded as retired/abandoned; otherwise inconsistency is fatal. This prevents restoration from resurrecting returned, abandoned or frozen C frames.

Normative decisions (user-approved; recorded by the implementing agent): the await hook is validation-only and must abort if any activation on the current thread is running and non-suspended; it never manufactures suspension or authority. Cancel injection has no additional invalidation hook: it does not invalidate ancestors, and errors unwind through the ordinary signal/try path.

### Required path coverage

* **Panic/signal:** use unwind-to immediately before longjmp. Coercion can allocate (`src/core/capi.c:80-90`), so native callers must already be suspended before entering it. A directly signaled native activation may be abandoned and its pending token cancelled only on a genuine crossing; the hook does not authorize raising from the terminal pending phase.
* **Callback catches its own error:** suspend ancestor, callback installs try, signal unwinds to callback-local watermark, restore keeps ancestor/cookie live, callback returns, explicit resume revalidates and rekeys. Inner activations are abandoned, not the ancestor. Callback errors caught outside the executor abandon the executor. A try created before a native call preserves only its pre-entry watermark.
* **GC:** retain the exact current guard comparing signal_buf with gc_signal_boundary (`src/core/capi.c:73-76`). Callback-local try/catch during collection remains allowed; only an unwind crossing the collection boundary aborts. Do not replace this with `if (gc_active) abort`. Recovery hooks run only after that guard; they neither clear gc_active nor make a forbidden collection unwind recoverable.
* **Await:** `bender_await` flushes then signals EVENT (`src/core/ev.c:1061-1067`). Native authority must be suspended before entering await/its flushing operation; unwind-to handles actual C frames crossed. If a nested VM signal is converted into freeze of still-live ancestors, those ancestors were not crossed and remain suspended/live.
* **Nested C freeze:** the loop freezes live C frames with suspend_swap and later reenters run_vm (`src/core/vm.c:3524-3550`). Park/load at the register hooks moves all surviving try/activation/cookie chains; no rekey is attempted while frozen. After normal resume the original explicit cookie resume revalidates before effects. Actual nonlocal crossing and physical stack freeze are distinct transitions.
* **Fiber and host parking:** cover all save/load variants (`src/core/vm.c:3657-3690`), suspend_swap (`:3697-3714`), trampoline result switch (`:3786-3794`) and continue's caller/target exchange (`:3956-3988`). No fallible allocation is inserted after registers/chains are exchanged and before the corresponding context swap. Sidecars needed for first resume are reserved before the exchange.
* **Cancel injection:** continue_signal marks the deepest child for signal delivery (`src/core/vm.c:4018-4030`); do not invalidate ancestor chains there. Load the target's suspended chain first. Error injected at raw yield raises through panic (`:3733-3742`) and uses exact unwind-to; error detected in the nested-call freeze loop (`:3529-3544`) cancels only activations actually abandoned as that call unwinds. Non-error injected suspension re-parks the same chain; it must not resume native authority. All injection exits require checked cookie handling before subsequent native effects.

## 6. Save/load, teardown and ownership

Existing snapshots copy the entire TLS VM before load refreshes the scaffold generation (`src/core/state.c:92-98`). The public API already restricts switching to quiescent exclusive owners and promises no cross-thread migration (`src/include/bender.h:2613-2623`). Proposed enforcement is stronger and explicit: before **either** copy, inspect an independent current-thread execution registry as well as source and destination VM sidecars. Refuse if any v2 activation exists (including READY, SUSPENDED, FROZEN, FRAME_READY, DEOPT_ONLY or pending), any parked fiber/host chain contains a native activation, or any outstanding v2 cookie/transition exists. Checking just TLS top or `bender_vm.fiber` is insufficient. The legacy void save/load calls produce a nonallocating fatal refusal before any state overwrite; no debug-only assert and no silent fallback. Saved snapshots cannot own active native records.

Quiescent save/load invalidates old value handles and transfers a single heap-sidecar ownership ticket; load logically consumes the snapshot authority and assigns a new generation. Duplicate/stale tickets are rejected before copy. This sidecar enforcement does not extend the public BenderVM layout or make copying opaque snapshots by arbitrary C supported. Deinit refuses active native execution/parked native chains before destroying their storage; quiescent teardown retires incarnation and records. Metadata records and code lifetime remain process-long.

Each VM has exactly one execution owner `(thread identity, lane identity, owner generation)`; every API verifies it via current TLS. No concurrent entry, check, mutation, save/load or destruction. Cross-lane/thread transfer is **not supported in v2**, even at a frozen checkpoint; attempts fail before ownership mutation. Independent VMs/lanes have independent chains and never share handles. A future quiescent transfer API would require drained producers, empty chains, a new owner ID/generation and synchronized handoff; it is not implied by using atomic ID counters. Existing external interrupt producers are not granted executor authority by these rules.

## 7. IDs, exhaustion and fork

Existing generation issuance uses a process-wide lock-free CAS counter, stops at UINT64_MAX and does not wrap (`src/core/state.c:54-65`); the internal header says a child continues the inherited counter (`src/core/native_poll_v2.h:1-5`). Extend that *policy*, not necessarily that exact allocator, to VM incarnations, owner/stack/frame/try/activation/invocation/suspension/descriptor/private IDs. Zero is invalid, no reuse within a process lineage, no issuing per ordinary poll. Bounded side storage allocation/resource failure is handled before effects.

Reserve frame serial and all side storage before every frame creation that could be native-visible, including interpreter-created frames before v2 attachment. If serial exhaustion would prevent a new frame identity, refuse creation before stack mutation with a VM resource error, not an untracked frame. First native entry without IDs deopts before effects. Callback resume that cannot mint a fresh invocation ID returns STALE/zero handle and, for a verified live RUNNING TLS-top activation, consumes the cookie and enters DEOPT_ONLY, permitting only checked published VM exit with its last-issued ID; it never resumes old authority or mints an ID for deopt. If a failed checked call-enter has already crossed a fallible VM seam, its actual unwind is handled by section 5; it must not report a fictitious pre-effect failure after pushing. Existing frame serials remain usable after issuer exhaustion; no new identity may wrap. Resource errors arising under collection obey the GC crossing rule, not an exception to it.

**Proposed fork decision: process-local lineage, no child rekey.** Parent and child retain inherited live activation/try/frame identities and counters; identity scope is explicitly `(OS process lineage, numeric ID)`, not globally unique across processes. Tokens/cookies are not serializable, transferable by IPC or valid across an exec. There is no cross-process shared authority table; duplicated numeric IDs cannot authenticate in the other process. Child counters continue inherited values without reset. This lets a caller suspended around a fork callback return and explicitly resume in both processes: its live C stack, sidecar, try watermarks and owner identities were duplicated together, so no stale-pointer child repair or ancestor resurrection is needed. Child logical thread owner identity is retained for the one surviving thread, not compared to a cached parent OS thread ID.

Only a verified single-threaded, quiescent-with-respect-to-runtime-locks fork is supported. Native activations may exist but must be SUSPENDED, with no pending ledger or mutation transaction, and only the calling thread's stack chains may be live. All runtime registry/sidecar locks must be known unlocked before fork; signal masking and event backend preparation are paired with this check. The v2 ID allocator must be lock-free; no inherited mutex is taken merely to issue IDs. A threaded fork is rejected before syscall on supported runtime fork paths; an embedder directly forking a multithreaded process then entering the runtime in the child is unsupported (child may exec/_exit only). Do not pretend a child-side mutex reset repairs lost owners or half-mutated tables. A complete lock/worker inventory and rejection test is an implementation gate.

This is consistent in direction with the current documented single-threaded fork restriction (`src/core/os.c:1587-1594`), but adds v2 activation/lock checks. The current supported path checks/prepares event state, forks, and rebuilds the child backend while continuing execution (`:1603-1620`); this is why simply invalidating all child invocations would strand a live caller. Fork failure preserves suspended cookies normally. Plan 9 or embedding paths lacking equivalent single-thread/lock proof refuse fork while v2 is initialized until that proof exists. This is an explicit user decision, not an already-approved change to fork semantics.

## 8. Compatibility and remaining boundaries

Preserve every v1 public layout/symbol and old count/no-interrupt path; never reinterpret an old descriptor's trailing memory. Public try and frame/fiber sizes are unchanged (public definitions include `src/include/bender.h:1018` and `:1176`; fixed try layout at `:1833-1845`). Sidecars add runtime bookkeeping and fatal active-snapshot restrictions, which must be called out in embedder migration notes. No separately versioned try family is required by this proposal; adding one later is a separate public ABI decision.

New static objects have hard v2 symbol references: old runtimes fail link. Dynamic artifacts require eager symbol resolution; no claim that this blocks constructors before they run. Install major-2 headers and a runtime feature/version marker together; unsupported builds provide deterministic UNAVAILABLE registration/API results (except that targets unable to express the fixed layout cannot compile v2 artifacts). Existing v1 artifacts remain count-only; mixed count execution must be tested with truly precompiled v1 objects, not just regenerated source. No thunk can authenticate an old inline counter access. Unknown/native image admission and executable provenance remain separate prerequisites to eventual time-mode enablement.

Prior independent-review open items (`docs/internals/time-based-quantum-adversarial-review.md:159-163`) remain deferred as follows: already-charged continuation and its future-turn identity (:159), request selection/ack linearizability and signal-safe transport (:160), producer/control-block lifetime and draining (:162), and nested/runnext scheduler slice ownership/cause propagation (:163). Section 6 resolves only native-active snapshot refusal/owner restrictions, not producer lifetime. Count-only LEGACY_INTERRUPT deliberately does not distinguish external versus quantum. No guarantee of hard 1 ms response, progress for unpolled C or preemption is introduced.

## 9. Measurement and acceptance plan — no overhead claim

There is no prediction of loads, nanoseconds, ratio, throughput neutrality or net scheduler savings. Architecture, compiler, TLS model and linking can change all of them. Approval of this design does not waive a measured regression gate.

1. Build consumed-result microbenchmarks for **each** VM, FRAME, POLL and CUSTOM exit, plus CONTINUE true/false and rejected/stale checks. The caller must consume and validate all result fields in a checksum outside the timed region; prevent dead-code elimination, inspect generated assembly, separate harness cost, and test real call/return rather than a constant-folded mock. Measure entry, check, publication, exit validation/consumption and recovery separately. Record cycles, retired instructions, cache misses (L1/LLC where supported), branch events and TLS access/resolver activity. Report unavailable counters explicitly, not inferred values.
2. Exercise direct attached, lazy attach (cold and warm), private dispatch, and nested callback/VM/frozen-stack paths. Include TLS local/initial/general-dynamic models as supported, static and DSO links, PIC/non-PIC where applicable, cold/warm descriptor metadata and registry sizes. Distinguish one-time attach/copy work from steady execution. Measure every exit reason on every applicable route, including FRAME with native and interpreter targets.
3. Instrument dynamic conceptual true/false polls, poll function calls, exit counts by reason, executor entries, callback suspensions/rekeys, frame chains, actual scheduler trips and instructions between polls. Counters used for explanation run separately from uncontaminated timing binaries unless their cost is quantified. Do not divide total wall-time difference by an estimated static poll count and label that isolated cost.
4. Run randomized paired v1/v2 same-workload throughput and response-latency trials at count budgets **1, 2 and 200**, with identical compiler/flags/linking/ISA, valid outputs and equivalent input. Include representative numeric loops, calls, nested callbacks, GC-heavy/private/PC0 paths, event/timer/I/O/cancel contention and mixed v1/v2 processes. Report distributions, paired confidence intervals, throughput plus median/p95/p99/max service and cancellation latency, dynamic poll/exit frequencies, host load, affinity, thermal/clock controls, warmup and repetitions. No result at budget 200 substitutes for 1/2, and no microbenchmark substitutes for whole-workload latency.
5. Before implementation acceptance, agree numerical throughput/latency tolerances with the user, run clean baseline/revised pairs, retain raw data and scripts, and obtain independent review. If the agreed gate fails, stop for design review; do not silently introduce batching or a counter pointer.

Correctness acceptance additionally requires a state-machine trace matrix covering all section 5 paths; callback-local catch during GC versus forbidden crossing; same-offset frame reuse; normal and injected frozen resumes; host/fiber nested parking; terminal-phase allocation refusal; pending plus every conflicting exit; real unwind cancellation exactly once; FRAME origin/target distinction; cookie replay/false/stale/null outputs; ID/resource exhaustion at every issuance boundary; save/load with only parked native ancestors; single-thread fork caller survival and threaded-fork refusal; unsupported/no-interrupt builds; direct/lazy/private ambiguity; DSO lifetime contract; and old precompiled v1 coexistence. Test all emitter PC/slot/effect traces, debugger/mutation invalidation and count differential behavior at 1/2/200. A missing hook audit or incomplete metadata validation blocks implementation acceptance even if tests happen to pass.

## 10. User decisions

**Status (2026-11-28): the user approved all eight decisions below as proposed.** Implementation proceeds in count mode first, behavior-identical, with §9 as the acceptance gate.

The decisions, as they were put to the user:

1. Accept the separate major-2 symbol/header family, pointer-scoped invocation plus value handle, exact 80-byte result, statuses, descriptor fields/limits/capabilities and unsupported-target policy.
2. **Callback authority:** require suspension before arbitrary callback/allocating/finalizer/VM seams, explicit cookie resume with fresh invocation ID, and strict terminal pending phase with all potentially allocating publication before polling. Callback-local catches remain legal; crossing a GC boundary remains fatal.
3. **Try ABI:** approve ABI-preserving side-stack hooks and resource-failure policy with *no* new public try family/layout change. If a separately versioned public try family is desired instead, this design must be revised; do not append to BenderTryState.
4. **Fork policy:** approve process-local lineage and preserved live suspended caller in a proven single-thread/lock-quiescent fork; reject threaded/runtime-unsafe fork rather than child rekey or inherited-lock repair.
5. **No-interrupt protocol:** retain validation calls and prohibit POLL tokens even though legacy accounting is compiled out; preserve distinct CUSTOM exits.
6. **Per-poll/false validation:** validate every conceptual poll including false conditions, with no batching or public live counter. Any later optimization requires a separate measured and reviewed contract.
7. Accept nonallocating fatal post-effect/protocol failure and active save/load refusal, including parked activations; quiescent exclusive ownership only, no v2 lane/thread transfer. Accept explicit process-long DSO/code retention rather than automatic pinning.
8. Accept mixed v1/v2 count-only migration, hard symbols and continued deferral of time policy, continuation, request/ack, producer lifetime, scheduler ownership and pre-load image admission. User selection of approximately 1 ms does not itself approve any of these hidden choices.

This revision establishes a reviewable document, not runtime correctness evidence or permission to implement unapproved public behavior.
