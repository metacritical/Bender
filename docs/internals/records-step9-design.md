# Records step 9: native record construction and typed field access

AI-authored design (2026-12-14), agent-written. Revision 1 folds in the independent strong-tier review (§7). It covers Goose #2 step 9 (`todos.md`) and the open follow-up "non-tail record construction in the light tier". Owner decisions that bind it:

- `def` constants get an identity check at attach time, and `var`/`:redef` bindings keep a per-call guard;
- compiled code stays VM-bit-exact;
- optimisations are automatic;
- no benchmark-specific code.

The probes below were agent-run against master `b01e9a1dc` (`build/bender` with `NATIVE_EXECUTORS=1`). The probe sources and logs are in `~/.claude/jobs/d1e51eed/tmp/rec9/`, which is not tracked. Every number needed for a decision is copied into §5.

References: `records-design.md` (steps 1–10, §10 N1/N2), `native-general-tier-design.md` (B1, §2.4–2.6, §12), `static-analysis-handoff.md` (S2).

## 0. Summary

1. **Field access is the gap; construction is not.** These rows already run in light frames and loop executors, with no VM exits per access (§5.2). Each record field operation still costs about 130–170 instructions there, against about 6 for an array index. The mechanical array variants of the same sources show the bound: binarytrees −37%, merkletrees −49%, lru −31%, nbody −92%.
2. **nbody does not need B2.** The array (AoS) variant of `nbody-records` runs at 27.70 G, the same as the SoA port (27.39 G). It gets there through the existing frame-executor loop strips (12 strips). The record variant gets 0 strips. Record field operations in the strip, with `:f64` held in C doubles, are enough.
3. **Non-tail construction alone gains nothing today.** In the probe `lru-helper`, `lru-put` becomes light because the constructor moves into a light helper. The result is 102.19 G against 102.05 G. Construction is still worth doing, as an enabler: once access is cheap, `lru-put` must not be the one function that stays in the VM. It is ordered after the access work.
4. **Mechanism: static site tables, not mutable inline caches.** Each field site with a constant keyword gets a compile-time list of up to 4 `(guard word, offset, kind)` entries, one per record type in the program that has that field. Each guard word is bound once at image init from the type's structural key. At run time the check is one 32-bit load, a mask and a compare against the object's own GC header word. Nothing is written at run time, so there are no races between lanes and no invalidation. Because the test is on the object's own type, a redefinition can only cause a miss, never a wrong load.

## 1. Non-tail record construction in light native code

### 1.1 Today

- `classify-call` (`tools/native-gen-select.ben:92-126`) closes a call site only in these cases: a self call, a constant or upvalue callee that resolves to a light candidate, the `array/new-filled` cfunction, or a `call1`/tail container read.
- `(Entry key value nil nil)` in `lru-put` is a 4-argument `call`. In an AOT image the callee is `ldu` of the thunk slot bound by `(def Entry (record/define ...))`, and the call map has it only as `extern 6 Entry`. So it falls through to "call of an unresolved callee", and the whole function stays in the VM.
- Tail constructors work, but only by trying every unknown tail callee as a container first, then as a record (`emit-tail-container`, `native-gen-frame.ben:107-121`; `emit-record-ctor`, `native-gen-alloc.ben:68-85`; `bender_record_native_ctor_admit`, `record_fast.c:130-143`).

### 1.2 The proof: local facts only

A new tool module, `tools/native-record-bindings.ben`, builds a **record binding table** per unit, from bytecode only:

- **(a) Constant callee:** `ldc k`, where `constants[k]` is a `:core/record-type` value. This happens in evaluated or JIT code; AOT thunks hold the `record/define` cfunction instead (`loop-executor-record.ben:18-23`). The structural key K is read from the type value: module, name, `record/fields`, and the kinds through a new reflection call or `ffi/layout`.
- **(b) Module binding through an upvalue:** `ldu dst E S`, where (E, S) resolves to a slot of the unit's thunk frame, and all of the conditions below hold.

  Do not assume that E = 0 names the thunk: in a nested closure, env 0 is the enclosing function. Resolve (E, S) through the funcdef environment chain (each def's `:environments` up to the thunk), or reuse the call map's existing `ldu` name resolution (`native-gen-select.ben:106-110`, `cmap`). An `ldu` that does not resolve to a thunk slot gets no entry.

  The conditions:
  - in the unit's thunk, slot S has exactly one writer;
  - that writer is the result of a `call` whose callee is `ldc <record/define cfunction>` and whose three pushed arguments are `ldc` constants (a name string, a bracket tuple of field symbols and kinds, a module string);
  - no definition in the unit has a `setu` to (thunk, S).

  This is exactly what `defrecord` expands to (`boot.ben:3277-3282`). The key K is computed by the same parser as `record/define`, so a malformed field list gives no entry. The site then fails as today.
- **(c) Everything else:** `var`, `:redef` (the load is a ref-cell `geti`, not `ldu` of the value), parameters, other units. No entry. A non-record callee must not become a per-call boundary, so (c) stays refused, as today.

The table also lists **every record type the program defines** (each K, with its fields, kinds and module). §2 uses that list.

`classify-call` gains one arm, placed before the "unresolved" fallback. If the callee writer is (a) or (b), it returns `@{:kind :record-ctor :tail bool :key K :via :const|:upvalue}` and is closed. The arm applies to `call`, `call1` (a one-field record) and `tcall`. A tail site with a known key skips the container attempt. The table reaches `plan` through a new option, `:record-bindings`. It is empty when `program-uses-records?` is false, so programs without records keep byte-identical selection and output (callgraph golden).

### 1.3 Guard

The record descriptor is bound per image: each K is interned at `native_init` (§2.2), giving `nxr_desc_K`. The site guard is `bender_record_type_unwrap(callee) == nxr_desc_K`. It is exposed to generated code as `bender_record_native_type_desc(Bender)`: an abstract tag check, a type compare and one load, about 6 instructions plus a call.

**Decision (review, Q1): a per-call guard for both (a) and (b).**

- **(b) `ldu` module binding.** No attach-time value exists: the thunk has not run when the descriptor attaches, and the same definition can be closed over by several environments, lanes or reloads.
- **(a) `ldc` constant.** It gets the same guard. No attach-check list is added to light descriptors.
- This repeats `native-general-tier-design.md` §12 deviation 1, for the same reasons: the guard is sound in every attach order, and it costs a few instructions against a construction of 50 or more.
- A per-environment one-shot latch is **rejected**: it would be mutable state shared across lanes.

**Guard miss:** the code falls back to the existing dynamic path, `bender_record_native_ctor_admit(callee, …)`, and then to `NX_BOUNDARY(k)`. A non-record callee becomes a boundary.

**Failed bind:** if the bind failed (§2.2), `nxr_desc_K` is NULL. Then the guard can never succeed (`bender_record_native_type_desc` returns a non-NULL descriptor or NULL, and NULL is never taken as a hit). The site always takes the dynamic admit, and its `if (!nxrd_)` boundary covers every remaining case.

### 1.4 Emission: admit → poll → construct → root → `nf_gate`

This goes in a new emitter module, `tools/native-gen-record.ben`, so that `native-gen-alloc.ben` does not grow. For `call A C` with N pushed arguments:

```c
{ Bender nxcv_ = s[C];
  if (f->stack_overflowed || f->stacktop > f->maxstack
      || f->stacktop - f->stackstart != N) NX_BOUNDARY(k);       /* VM raises arity/overflow */
  const Bender *nxra_ = f->data + f->stackstart;
  const void *nxrd_ = (nxr_desc_K && bender_record_native_type_desc(nxcv_) == nxr_desc_K)
                      ? nxr_desc_K : bender_record_native_ctor_admit(nxcv_, N, nxra_);
  if (!nxrd_) NX_BOUNDARY(k);
  /* admit: only when K has numeric fields (static), the scratch-store
     validation of record_fast.c:135-141, specialised per kind */
  if (nf_poll(cx, d->bytecode + k)) NF_EXIT(k, NF_UNWIND_INTERRUPT);
  Bender nxco_ = bender_record_native_ctor_new(nxrd_, N, nxra_);   /* stage C4: inline young bump */
  s = f->data + f->frame; s[A] = nxco_; f->stacktop = f->stackstart; /* root */
  nf_gate(cx); s = f->data + f->frame; }
```

- **Admit before poll.** Admission has no effects, so a failed admit exits at `k` and the VM redoes the poll and the call. This is the order the tail constructor uses today.
- **Root before gate.** The record is stored to slot A before `nf_gate`, and the tail form roots it in the dead callee slot. This follows d3878098a.
- **Validation.** Numeric validation is per kind, with the kinds known statically. An all-`:value` type has no validation code.
- **Inline construction (stage C4).** A GC-owned young-allocation helper, `bender_native_young_record(f, ytop, desc)`, lives next to `bender_native_young_array` (`bender-native-alloc.h` and its runtime side), not in record code.
  - **It owns the whole header policy:**
    - the memtype and id word;
    - the ISOLATED page bit;
    - the birth state that G1 Step 5 introduces (OLD/AGED; `gc-generational-step5-design.md`);
    - the charge `bender_record_new` makes (`gcalloc_inline_charge(BENDER_MEMORY_RECORD, obj_size, charge)`);
    - the work counters, including the `BENDER_WORK_COUNTING_FAST` accounting (`record.c:47`).

    So header and birth rules stay in one place, and Step 5 changes one helper.
  - **It declines (NULL)** when the cursor has no room, `cx->ytop` is NULL, or the helper does not cover the current configuration. The code then calls `bender_record_native_ctor_new`.
  - **Stores:** birth stores take no barrier, as in `bender_array_n`. Generated code stores the fields at the static offsets checked at bind (§2.2).
  - **Coordination:** C4 lands after G1 Step 5, or is rebased onto it with that owner's review.

## 2. Typed field access

### 2.1 Today's cost

The receiver passes through `bender_native_container_call_fast` (`table.c:279`) or the loop ladder's `case BENDER_ABSTRACT` (`loop-executor-record.ben:71-77`), and then `bender_record_native_get`. The probe itself is about 55 arm64 instructions on a hit (disassembled `bender_record_fast_load`): the discriminator, a two-level chunk lookup for the descriptor, the keyword hash, the perfect hash, a name-length and byte compare, a kind switch, and the safe-NaN wrap. With the call, ladder and poll around it, the measured cost per operation is 130–170 instructions (§5.2).

### 2.2 Static site tables (SST)

**Binding at image init (new runtime module `src/core/record_native.c`):**

```c
BENDER_API uint32_t bender_record_native_bind(const char *module, const char *name,
    int32_t nfields, const char *const *field_names, const uint8_t *kinds,
    const uint32_t *expect_offsets, uint32_t expect_size, const void **desc_out);
```

The function interns K under the registry lock. It is idempotent: when the thunk later runs `record/define` with the same key, it gets the same id. It then compares the runtime layout with the compile-time offsets and size. It returns `(id << 16) | BENDER_RECORD_MEMTYPE`, or `UINT32_MAX` in any of these cases:

- the layout differs (`BENDER_NO_NANBOX`, ILP32, a future layout change);
- the registry is full or interning fails;
- the runtime is a `BENDER_TEST_RECORD_SLOW` build (`record_fast.c:28-34`), so the transcript gate `make test-record-fast` also disables every SST arm and keyed constructor.

On every failure `*desc_out` is NULL.

Large records (on the malloc-large path, `slab_class < 0`) are bound normally, and the bind reports the large flag in a second output. Their SST **reads** are emitted, since the size is known at compile time. Their `:value` **stores** are not emitted, and go to the probe (the large barrier tail, `bender_record_barrier_large`).

**Order and threads (decision, Q2/Q3):**

- `native_init` calls the bind once per K, eagerly, and stores the results in `static uint32_t nxr_gw_K` (initialised statically to `UINT32_MAX`) and `static const void *nxr_desc_K` (statically NULL).
- These bind calls are emitted **before** `bender_cfuns` and `bender_native_registry_add` in `native_init` (`callgraph-native-lib.ben:535-570`), so no native code is reachable before its statics are set.
- `native_init` runs exactly once, from the AOT `main` (`mkimage.ben:1035-1039`), after `bender_core_env` and before the image thunk and any lane or thread starts. So plain static stores suffice; the generated code carries a comment that states this rule.
- If binding ever becomes lazy, it must publish through `BenderAtomicInt` release/acquire.
- Eager interning is accepted (Q2). It registers types the program may never construct, which costs only type-id budget.

**The guard (in `src/core/record_native.h`, which generated code includes):**

```c
#define BENDER_RECORD_GUARD_MASK (0xFFFF0000u | BENDER_GC_TYPE_MASK)  /* = 0xFFFF001Fu: id | memtype only */
static inline uint32_t bender_record_guard(const void *payload)   /* = bender_abstract_guard_word, masked */
```

**The mask keeps only the id (bits 16..31) and the memtype.** It must exclude every mutable GC bit:

- YOUNG 0x100, DISABLED 0x200, ISOLATED 0x400 and the epoch (`gc.h:41-60`);
- the G1 Step 5 bits in the low byte: REMEMBERED 0x80 and AGED 0x40 (the type mask narrows from 0xFF to 0x1F), and OLD 0x8000 (`gc-generational-step5-design.md:29-33,117-137`).

A mask of `0xFF` in the low byte would make tenured or aged records miss silently.

- **Until Step 5 lands:** `BENDER_GC_TYPE_MASK` is defined by Step 5. If C1 lands first, it defines the mask as `0xFFFF001Fu` with a static assert that every memtype is at most `0x1F`. Step 5 then replaces the literal with its macro.
- **Static asserts** (next to `bender_record_id`, `record.h:93`):
  - the mask excludes YOUNG, DISABLED, ISOLATED and `BENDER_MEM_EPOCH_MASK`;
  - once Step 5 defines them, it also excludes OLD, REMEMBERED and AGED;
  - `BENDER_RECORD_MEMTYPE & ~BENDER_GC_TYPE_MASK == 0`.
- **ABI version:** `record_native.h` is part of the native ABI. It is tied to the native ABI or config version that Step 5 bumps, so a stale generated library with an old mask is refused at load.

**Why nothing else can match:**

- An ordinary abstract has `record_guard == 0` (`bender.h:1347-1351`), so its masked word is 0.
- Every live record has memtype 14 in its low bits.
- `UINT32_MAX` has bits 5..15 set, which the mask always clears. **So an unbound or refused entry can never match anything.** No separate "enabled" flag is needed.

**Site table:** a site qualifies when its key is a constant keyword. That covers:

- `callk` / `call1` with an `ldc` keyword argument (`(r :field)`);
- `get`/`in` with an `ldc` keyword;
- `put` with an `ldc` keyword key;
- keyword-callee sites, `(:field r)`: a `call1` whose callee slot's nearest writer is `ldc <keyword>`. The VM sends these through method resolution to `bender_in`, so the arm must reproduce the VM's lookup order for a record receiver. C2 checks that against `call_nonfn` before emitting it.

For field name f, the candidates are the program's record types that have a field f. **Decision (Q4):**

- the cap is 4 candidates, in declaration order;
- with more than 4, the site gets an SST only when a local fact (§2.4) narrows it to one type;
- PGO ordering is out of scope for v1.

Emitted arm (read, light frame), placed before the existing container path:

```c
if (bender_checktype(x, BENDER_ABSTRACT)) {
  const char *nxp_ = bender_unwrap_abstract(x); uint32_t nxg_ = bender_record_guard(nxp_);
  if (nxg_ == nxr_gw_K1) { <load kind1 at off1> goto done; }
  if (nxg_ == nxr_gw_K2) { ... }
}
/* existing path: container_call_fast / record probe / boundary */
```

**Loads, by kind:**

- `:value`: `memcpy(&out, p + off, sizeof(Bender))`.
- Numeric kinds: `num_kind_load(KIND, p + off, 0, &out)` from `num_kind.h`, which native C already embeds, with a constant KIND that the compiler folds. A 0 result (a 64-bit integer past ±2^53) falls through to the probe and then to the generic path, which decides the result. It may raise, or return a boxed int64 under `BENDER_INT_TYPES`; native code never guesses.

**Stores, by kind:**

- `:f64`: requires a number, then `memcpy`. It cannot fail otherwise (`num_kind.h:28-39`).
- Other numeric kinds: `num_kind_store(KIND, …) == NUM_KIND_OK`. The function checks before it writes, so a miss mutated nothing.
- `:value`: `if (!bender_gc_value_immediate(v) && vm->heap_strict_live) miss;`, then the store, then the barrier through an exported `bender_record_native_barrier(payload, v)`. That function is a thin wrapper that calls `bender_record_barrier` (`record_fast.h:31-38`), so the `BENDER_TEST_RECORD_NO_BARRIER` mutant build still removes the barrier at SST sites. `test-record-gc-mutant` gains SST store sites (light frame and loop ladder), which the mutant must make fail. Large records keep their `:value` stores on the probe path. The light tier reads `cx->vm`. The loop executors use their existing VM pointer.
- Every store commits the PC first, as `put` does today, so a barrier panic happens at a committed PC.

**Where the arms go:**

| Tier | Site | Module |
|---|---|---|
| Light frames | `emit-container` (`callk`/`call1`) and the `get`/`in`/`put` ops | `native-gen-frame.ben`, `native-gen-ops.ben`; one call each into `native-record-sst.ben` |
| Loop executors (boxed ladder) | `get-arm`, `in-miss`, `put-term`, `callable` | `loop-executor-record.ben` (stays ≤ 150 lines; the SST text comes from `native-record-sst.ben`) |
| Loop strips (unboxed) | new receiver state `:rec` | new `tools/native-loop-strip-record.ben` (§2.3) |

### 2.3 Unboxed `:f64` / `:i64` fields in loop strips (the nbody path)

`native-loop-strip-array.ben` and `-recv.ben` already handle containers in strips: receiver slots are guarded at entry or at a "container read", and failures go to cold exit-before blocks. Records add a receiver state `:rec`:

- **Source of `:rec`:**
  - an entry value that a field use reads, guarded at entry against the site table's guard words;
  - or a container read whose result is used as a record receiver (`(bodies i)` in nbody), checked at the read: the element must be an ABSTRACT whose guard word is in the slot's candidate set, else the strip exits before the read.
- **Candidates per receiver slot (v1):** a `:rec` slot must have **exactly one candidate type**, or candidates that **agree on offset and kind for every field the strip uses on that slot**. Then a matched guard fixes one layout for the whole region. Any other slot refuses the strip, which keeps the boxed ladder with its SST arms. nbody has one type.
- **Lifetime of the payload pointer:**
  - the GC does not move objects;
  - a strip allocates nothing and runs no Bender code;
  - an object's type id never changes;
  - so the payload pointer is valid until the slot is written again.

  The payload pointer and the matched layout are **C locals of the strip**. They do not survive a strip exit: a re-entry re-runs the entry or container-read guards. This mirrors the container receivers of `native-loop-strip-recv.ben:20-24`. Values are still re-read at every access, as for arrays.
- **Reads (strip slots are C doubles, `native-loop-strip-int.ben:5-7`):**
  - a `:f64` read is `double v; memcpy(&v, p + off, 8)`, then the safe-NaN canonicalisation of `bender_wrap_number_safe`, so the C double holds exactly the bits the VM would box;
  - a `:f32` read widens to double and canonicalises NaN in the same way;
  - `:s8` through `:u32` fields load as exact doubles, as `num_kind_load` does;
  - `:s64`/`:u64` fields load as exact doubles, and the strip exits before the PC when the value is past ±2^53.
- **Writes from a C double d, each reproducing `num_kind_store` (`num_kind.h:27-59`):**
  - `:f64`: a plain store (no barrier, and it cannot fail);
  - `:f32`: the same thresholds as `num_kind.h:29-39`, never a plain `(float)d`, which is undefined out of range:
    - `d >= ldexp(1,128) - ldexp(1,103)` stores +INF, and the negative mirror stores −INF;
    - otherwise `d > FLT_MAX` stores FLT_MAX, and the negative mirror stores −FLT_MAX;
    - otherwise `(float)d`;
  - integer kinds:
    - first the exactness test `bender_checkint64range(d)` (otherwise `NUM_KIND_EXPECTED_EXACT_INTEGER`, `num_kind.h:42-48`);
    - then the sign and magnitude split, then `num_kind_store_integer`'s range test;
    - any failure exits before the PC without writing, and the boxed op raises.
  - `:value` writes and reads are not in strips in v1 (decision, Q6). They exit to the boxed op, which still has the SST arm.
- **Polls and exits** are unchanged. The existing chunked poll protocol already makes strips resumable, so **B2 is not needed**. B2 (Tier-A loop kernels as light bodies, `native-general-tier-design.md` §3, §6.5) would matter only to go beyond strip quality, for example to vectorise across bodies. The probe in §5 shows that strip quality equals the array port.

The planner `native-loop-strip-plan.ben` is 596 lines, so it gets only one hook call: the read and write op tables consult `native-loop-strip-record` for keyword-keyed sites.

### 2.4 Statically known type at a site; the S2 hook

New module `tools/native-record-facts.ben`, one function:

```
(record-site-types ctx def-id pc slot) -> nil | {:keys [K ...] :proven bool}
```

- **v1, local facts only:**
  - the receiver slot's nearest writer in the same block (`nearest-writer`, `native-gen-select.ben:70-84`) is a `:record-ctor` site of key K → `{:keys [K] :proven true}`;
  - otherwise nil, and the SST lists every candidate in declaration order.
- **Use:** facts only order and narrow the SST. **v1 never drops a guard,** even for `:proven` (decision, Q5). The win would be one compare, and keeping the guard keeps one code shape for every source. This follows review findings 12 and 13 of the general-tier design: interprocedural facts are guarded, not hard.
- **Later, S2** (`static-analysis-handoff.md`, "slot is record type R") plugs in here through the facts sidecar:
  - S2 facts narrow the SST to one entry;
  - in IEPs only, after the forced-check differential exists, a proven fact may drop the abstract tag check, though never the guard-word compare, unless the owner decides otherwise.
- `tools/infer.ben` and `tools/callgraph-*` are not touched. Future integration points:
  - the sidecar reader in `callgraph-executors.ben`, next to `records-used` at :568;
  - S2's own consumer list.

### 2.5 Record-typed parameters and returns in the native ABI (B1)

- **Light frames (B1 Step 1).** IEP arguments and returns are tagged `Bender` values, and a record is an ordinary ABSTRACT value, so the tagged convention already carries records. Nothing changes; all the record functions in bt, mk and lru are already light (§5.1).
- **Raw payload pointers** follow B1 §2.5 rule 3: legal only while the slot holding the tagged value is live. That is always true at an SST arm, where the pointer is computed from the slot value and used immediately.
- **Tier-A refusal.** "Loop executors refuse record params/returns" in `todos.md` is Tier-A's refusal (`native-skip … loop requires resumable VM quantum polls`), which also applies to the array variant. The frame-executor strips serve that variant at port speed, so step 9 does not need Tier-A record slots.
- **Tier-A record slots** (`records-design.md` §10 N2, `callgraph-tier-a-record.ben`) are **deferred until B2, not dropped** (decision, Q7). If B2 makes Tier-A loop kernels light bodies, a record parameter becomes a tagged parameter plus an entry guard against the SST guard word, with the raw payload in a C local. The bind and guard machinery here is the same, so N2 reuses it.

## 3. Exactness

| Concern | Rule |
|---|---|
| Errors | Every arm misses by falling through to today's path (probe, container path, boundary), so the VM raises with its own message and stack. Misses: not a record, a different type, unknown field (no SST entry), s64/u64 past ±2^53, rejected numeric store, `:value` heap store under a live strict heap, large record, unbound or refused key. The existing `suite-native-record-frame.sh` error and stack-trace diff is extended to SST sites and the non-tail constructor. |
| Constructor errors | Arity is checked statically against the pushed count, so a mismatch is a boundary. Numeric arguments are validated before the poll, so a rejection is a boundary and the VM raises. The constructor never raises in native code. |
| Redefinition | SST entries are keyed on the object's own type id, so they are correct for any binding state. A changed `defrecord` interns a new id, and old instances miss and go to the probe. Constructors: (a) and (b) are guarded per call; `var`/`:redef` are never admitted (1.2c). |
| GC header bits | The guard compares only id and memtype (`0xFFFF0000u \| BENDER_GC_TYPE_MASK`). Promotion, aging, remembered, isolated and epoch bits never cause a miss, and never cause a false hit. |
| Test switches | Under `BENDER_TEST_RECORD_SLOW`, the bind refuses every key (`UINT32_MAX`, NULL descriptor), so all native record fast paths are off. `BENDER_TEST_RECORD_NO_BARRIER` reaches SST stores through `bender_record_barrier`. |
| Numeric stores | `num_kind.h` decides (shared with tvec, the VM and the probes). `:f32` uses its rounding thresholds. Integers use its range rules and must be exact integers. |
| NaN | Loads canonicalise as `bender_wrap_number_safe`; a strip's C double holds those bits. |
| GC barrier | `:value` store: store, then the barrier, with the PC committed. Numeric stores take none. Birth stores in the inline constructor take none (young, no safepoint between allocation and stores). |
| Strict heaps | A heap `:value` store while `heap_strict_live` misses (same rule as `record_fast.h:97`). |
| Allocation accounting | The constructor is `bender_record_new`, or (C4) an inline bump with the identical charge. `nf_gate` follows, with the result rooted. |
| Layout portability | Compile-time offsets are checked against the runtime at bind; a mismatch gives `UINT32_MAX`, so the arms are dead and correct (NO_NANBOX, ILP32, MSVC). Nothing is architecture-specific, and the C is plain C99. |
| Polls | SST reads add no poll. A `callk` read keeps JOP_CALL's one poll; light frames keep `nf_poll` after the hit, as today. |

## 4. Coordination with static analysis (S2)

- Step 9 reads only facts local to a unit:
  - the thunk binding table (§1.2);
  - the program's own `defrecord` list;
  - the nearest-writer constructor fact.
- Its only consumer hook is `record-site-types` (§2.4).
- S2 output, once it exists, is consumed there and nowhere else.
- No change to `tools/infer.ben` or `tools/callgraph-*` beyond wiring the new option in `callgraph-executors.ben`, next to `records-used`.
- The static-analysis agent should know two things:
  - the record binding table could seed S2's "slot holds record type K" facts for module-level bindings;
  - S2 never needs to prove field offsets: the SST guard covers them.

## 5. Probes (agent-run, instructions retired)

AOT `--native --no-auto-pgo --no-jit`, run with `BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_NUM_THREADS=1 BENDER_JIT=off`, bench sizes from `records-compare.sh`. Each probe's output hash at check size matches its row's record version.

### 5.1 Per-row upper bounds

| Row | Records, native (today) | Probe | Array port | Bound vs records |
|---|---|---|---|---|
| binarytrees 16 | 16.32 G, 86.7 MB | `bt-arr` (same source, `@[l r]`, index reads): 10.33 G | 12.91 G (`new-filled`+`put`) | −37% |
| merkletrees 16 | 28.84 G, 101.4 MB | (the port is the mechanical variant) | 14.72 G, 157.2 MB | −49% |
| lru 1000 1e7 | 102.05 G, 28.7 MB | `lru-arr` (Entry and Cache as arrays): 70.83 G; `lru-helper` (constructor in a light helper, so `lru-put` is light): **102.19 G** | 89.33 G (table cache) | −31% (access); constructor alone: 0% |
| nbody 8e6 | 357.59 G (0 loop strips) | `nbody-arr` (AoS arrays, same source): **27.70 G (12 strips)** | 27.39 G (SoA, 12 strips) | −92% |

- **Tier sets are identical between the record and array variants** of bt, mk and lru (`native-light.txt`), apart from `lru-put`. So the bound measures access and construction cost only, not admission.
- Records keep their memory win:
  - bt 86.7 MB vs 120.7 MB;
  - mk 101.4 MB vs 157.2 MB;
  - lru 28.7 MB vs 33.9 MB.

### 5.2 Micro (loop executor, `micro-rec*.ben`, per iteration)

| Variant | Native | Interpreter |
|---|---|---|
| 1 `:f64` read | 186 | – |
| 1 read + 1 `:f64` write | 308 | – |
| 2 reads + 1 write, `:f64` | 440 | 558 |
| Same with `:value` fields | 449 | – |
| Same loop on a 2-slot array (strip) | 17 | 333 |

- VM exits are 1 per 1000 iterations, for both the record and the array version (`executor-global-stats`), so the record cost is the ladder plus the probe, not exits.
- Per-operation cost in light frames, estimated from the row gaps:
  - merkletrees: about 14.1 G over about 83 M field operations and 15 M constructions, roughly 140 per operation;
  - binarytrees: about 6 G over about 45 M, roughly 130 per operation.

### 5.3 Expected gains and kill criteria

| Stage | Expected (instructions, native) | Kill / reshape if |
|---|---|---|
| C2: SST in light frames | mk −35..−45%, bt −20..−30%, lru −15..−25% | mk-records improves < 20% → find the remaining cost before going on. **Before gating C2,** measure how bt, mk and lru split their field operations between light frames and loop executors (`executor-global-stats`, per-tier counts). If loop executors carry a significant share, gate C2 and C5 together. |
| C3: non-tail and keyed constructor | lru −2..−8% on top of C2 (lru-put light); bt and mk small (tail constructor loses its container attempt) | after C2, lru < 1% and no row > 1% → park C3 (keep the doc) |
| C4: inline young record | bt and mk −3..−8% (≈15 M constructions × ~40 instructions) | < 2% on both → drop |
| C5: loop-ladder SST | rows with record loops outside strips; micro 440 → ~60 per iteration | micro > 120 per iteration → reshape |
| C6: strip `:rec` | nbody-records ≤ 33 G (≤ 1.2× `nbody-arr`) | > 60 G → reshape (find the strip refusal) |
| All | non-record programs byte-identical (callgraph golden); net non-negative panel | any golden diff on a non-record program is a bug |

Overall bound if every stage lands: bt ≈ 10.3–11.5 G, mk ≈ 15–17 G, lru ≈ 71–78 G, nbody ≈ 28–33 G. That is at or below the array ports on all four rows, with the records' lower RSS.

## 6. Staged commit plan

Each commit is gated by:

- clang `make test < /dev/null`;
- `make test-native-record`;
- `make test-record-fast`;
- `make test-callgraph-golden` (no diff for record-free programs; any diff explained);
- `records-compare.sh` plus the extended and micro A/B by instructions retired;
- verify-after-commit.

| # | Commit | Files (new ≤ 500 lines) | Gate specific to it |
|---|---|---|---|
| C1 | Runtime binding and guards | `src/core/record_native.c` (~200), `src/core/record_native.h` (~80, included by generated C); `bender_record_native_bind`, `bender_record_native_type_desc`, `bender_record_native_barrier`; Makefile, `meson.build`, amalgamation (appended at the end) | `test/c/test-record-native.c`:
- bind is idempotent, and the thunk's later `record/define` gives the same id;
- a layout mismatch gives `UINT32_MAX` and a NULL descriptor;
- under `BENDER_TEST_RECORD_SLOW`, every bind gives `UINT32_MAX` and NULL;
- a large type reports its large flag;
- `UINT32_MAX` never matches a record or an ordinary abstract;
- a record's guard is unchanged after it is promoted (YOUNG cleared), and with the Step 5 bits set (OLD/AGED/REMEMBERED);
- the static asserts on the mask hold. Nothing emitted yet, so golden is identical. |
| C2 | Binding table and SST in light frames | `tools/native-record-bindings.ben` (~250), `tools/native-record-sst.ben` (~300), `tools/native-record-facts.ben` (~80); one call each from `native-gen-frame.ben` / `native-gen-ops.ben`; bind calls in `native_init`, before `bender_cfuns` and `bender_native_registry_add` (`callgraph-native-lib.ben`, a few lines) | New fixture `test/fixtures/native-record-sst.ben` plus a script, compared with the VM including stack traces. It covers every miss in §3:
- a wrong type at an SST site, tvec and ordinary abstract receivers;
- an unknown field, s64 past 2^53, `:u8` range, a NaN payload;
- a strict-heap `:value` store;
- reads and stores on a 600-byte record;
- `(:field r)` sites.

Mutants:
- SST guard forced true: the suite must fail;
- SST store sites added to `test-record-gc-mutant`: with no barrier, it must fail. |
| C3 | `:record-ctor` classification | `tools/native-gen-record.ben` (~200; moves `emit-record-ctor` out of `native-gen-alloc.ben`); `native-gen-select.ben` +1 arm | `lru-put` light in `native-light.txt`; constructor errors (arity, numeric) under VM identity; a `:redef` binding and a `var` binding stay refused; a non-record `call` stays refused. |
| C4 | Inline young record construction (after G1 Step 5, or rebased onto it) | `bender_native_young_record` beside `bender_native_young_array`, GC-owned; emitter in `native-gen-record.ben` | Allocation counts (`BENDER_ALLOC_COUNT`) equal to the VM's; `BENDER_GC_VERIFY` and nursery-oracle runs of the fixture. |
| C5 | Loop-ladder SST | `loop-executor-record.ben` (calls `native-record-sst`) | Micro probe; `suite-native-record-frame` loop half. |
| C6 | Strip `:rec` receivers | `tools/native-loop-strip-record.ben` (~400); one hook in `native-loop-strip-plan.ben` and `native-loop-strip.ben` | Strip exactness fixture (NaN bits, `:f32` rounding, integer range exits, a type change between iterations, interrupts at the latch with budgets 2 and 3); nbody-records count of strips > 0. |
| C7 | `todos.md` and `records-design.md` status | docs | – |

**Cross-platform requirements:**

- Every runtime addition is portable C99.
- The guard is a `memcpy` load, as `bender_abstract_guard_word` already is.
- MSVC and GCC builds compile `record_native.c` through the existing source lists.
- Generated C uses no extensions beyond those the strips already use.


## 7. Review decisions (independent strong-tier review, 2026-12-14)

The review approved the design with required changes, all folded in above: the guard mask (§2.2), strip numeric writes and the C-double slots (§2.3), strip receivers with one layout (§2.3), resolution of upvalue bindings (§1.2), the GC-owned inline constructor (§1.4), test switches and mutants (§2.2, §6), and the bind order in `native_init` (§2.2). The open questions were decided as follows:

- **Q1, constructor guard:** a per-call guard for both (a) and (b). No attach-check list is added, and a per-environment latch is rejected (it would be mutable state shared across lanes).
- **Q2:** eager interning at image init is accepted.
- **Q3:** `native_init` runs exactly once, from the AOT `main` (`mkimage.ben:1035-1039`), after `bender_core_env` and before the image thunk and any lane or thread. So plain static stores suffice, given the bind order and a comment in the generated code. If binding ever becomes lazy, it must use `BenderAtomicInt` release/acquire.
- **Q4:** a cap of 4 candidates, in declaration order. With more than 4, the site is emitted only when a local fact narrows it to one type. PGO ordering is out of scope for v1.
- **Q5:** keep the guards even for `:proven` facts.
- **Q6:** `:value` strip reads stay on the boxed ladder in C6.
- **Q7:** Tier-A N2 is deferred until B2, not dropped.


## 8. Implementation status

The 2026-12-14 results below are from `perf/records-step9`, with agent-implemented
stages C1–C5 and C7. See §8.2 for the later C6 implementation. Instructions
retired are native AOT at bench size (`records-compare.sh` setup), measured
after each stage on the same tip build. Base values are those of §5.1.

| Row | Base | after C2 | after C3 | after C4+C5 |
|---|---|---|---|---|
| binarytrees-records 16 | 16.32 G | 13.82 G | 13.22 G | 11.73 G |
| merkletrees-records 16 | 28.84 G | 19.73 G | 19.19 G | 17.45 G |
| lru-records 1000 1e7 | 102.05 G | 88.81 G | 77.98 G | 76.89 G |

Kill criteria:

- **C2** (mk improves by at least 20%): mk improved by 31.6%, so C2 stays. Before gating
  C2, the split was checked. In bt, mk and lru every record field site is in a
  light frame, and the only loop executor is `main`, which only makes calls. So C2 was gated alone.
- **C3** (lru by at least 1%): lru improved by a further 12.2% (`lru-put` is now light),
  so C3 stays.
- **C4** (at least 2% on bt and mk): bt improved by 11.3% and mk by 9.1%, so C4 stays.
- **C5** (micro at most 120 per iteration): **this criterion fired.** `micro-rec.ben`
  (1 `:f64` read, plus 1 read and 1 write per iteration, loop executor) went from 443 to 257
  instructions per iteration with the arm in the ladder's abstract case. After a
  reshape that puts the arm before the whole call ladder, it went to 217. The rest
  is the boxed executor's own cost. Per iteration that is the compare and branch,
  three boxed adds with NaN-box checks, JOP_CALL's poll at each read, the PC commit of
  `put`, and the back-edge poll. The record part is now about 45 of the 217 instructions,
  disassembled per read: the guard, the keyword check, the load and the NaN
  canonicalisation. The step below 120 is the strip (C6), not the ladder. C5 is
  kept in its own form because it is a strict improvement. It is VM-exact, and its arms are covered by
  the fixture and the forced-guard mutant. It is flagged for the reviewer's
  decision.

  The other micro probes moved as follows (base `51b986ae8`, measured on this host):

  | Probe | Before | After |
  |---|---|---|
  | 1 `:f64` read | 191 | 114 |
  | 1 read and 1 write | 314 | 166 |
  | The `:value` variant | 440 | 209 |

  C5 is also what moves nbody-records: its field operations are in loop
  executors. It went from 357.59 G to 172.69 G native, with no strips.

Standard A/B: base `51b986ae8` against the tip (C1–C5). The extended programs were
built as in the manifest (`-c` and the manifest's `cc` line). Each row was measured
interleaved, base, tip, base, tip, taking the minimum. The tip-to-base ratio was
1.000 ± 0.001 on all 11 extended array rows, and within ±0.5% on all 9 perf.ben rows,
native and interpreter. The record rows came out as follows:

| Row | Base | Tip | Ratio |
|---|---|---|---|
| binarytrees-records | 16.39 G | 11.78 G | 0.719 |
| merkletrees-records | 28.54 G | 17.29 G | 0.606 |
| lru-records | 99.60 G | 76.71 G | 0.770 |
| nbody-records | 355.58 G | 169.57 G | 0.477 |

Peak RSS is unchanged.

Under heavy swapping, two non-interleaved runs of the same binary differed by up
to 9%. Only interleaved minimums are used above.

### 8.1 Deviations from the text above

- The header generated code includes is `src/include/bender-native-record.h`.
  The generated C is compiled with `-I src/include` only, so this replaces §2.2's
  `src/core/record_native.h`. It includes `bender-native-alloc.h`. It also has
  literal `#error` checks on `BENDER_NATIVE_ALLOC_ABI` 2, `BENDER_GC_TYPE_MASK`
  0x1F and `BENDER_RECORD_MEMTYPE` 14.
- **The key is checked at run time.** Light and loop descriptors attach
  structurally, and keyword constants are `BENDER_NATIVE_OPAQUE`, which is a
  live pool load. So a structurally identical function with another keyword can
  run the same native code. Every SST arm therefore compares the site's key
  against a keyword that `nxr_bind_all` interned and GC-rooted
  (`bender_record_native_same_key`, an identity compare of the bits). For `get`
  and `put`, the nearest `ldc` writer of the key slot is only a hint for the
  candidate list.
- `:value` stores call `bender_record_native_store_value`. An untraced value is
  stored inline. Any other value goes to `bender_record_native_store_ref`, which
  misses while a strict heap is live, and otherwise stores and runs
  `bender_record_barrier`. For a malloc-large type the bind leaves a second
  guard word, `nxr_gwv_K`, at `UINT32_MAX`, so its `:value` stores always go to
  the probe.
- The bind is `bender_record_native_bind(..., desc_out, large_out)`. It has one
  output more than §2.2.
- **(a) is not done.** §1.2 (a), an `ldc` record-type constant, is not implemented,
  because AOT thunks never hold one. (b) resolves only `ldu dst 0 S` in a definition
  directly inside a unit thunk, where environment 0 is `[-1]`. Slot S's
  `record/define` call must be its last writer, because the argument staging
  `ldc` reuses the slot. That is a selection fact only, since the per-call
  descriptor guard (Q1) decides at run time.
- **Inline birth (C4).** The GC-owned `bender_native_young_record_shape`
  (`src/core/gc_young_record.c`) fills a per-type shape: the slab class, the slot,
  the charge, and the flags (`RECORD | id << 16`; the young bit comes from
  `bender_native_young_header`). `bender_native_young_record`
  (`bender-native-alloc.h`) bumps the cursor, credits the major counter and
  zeroes the payload. The decline cases are `NfCtx.ytop` (NULL under work
  counters, `BENDER_ALLOC_COUNT`, poisoning and construction overrides) and a
  large type. Then `bender_record_new` runs. Birth state: no ISOLATED, OLD or AGED
  bit, exactly `bender_young_alloc_fast`.
- **Keyword-callee sites are not done.** These are `(:field r)` sites. The VM sends
  them through method resolution, and in tail position it reports "key ... not
  found". The fixture pins that behaviour.
- **Facts are local only.** `native-record-facts.ben` only reorders or narrows
  candidates when the receiver's nearest writer is a keyed constructor site.
  No guard is dropped (Q5).
- **No test seam is added for strict heaps.** The fixture does not cover a
  strict-heap `:value` store. The miss is the same rule as `record_fast.h:97`,
  inside `bender_record_native_store_ref`.

### 8.2 C6 implementation and qualification

The AI-authored `tools/native-loop-strip-record.ben` extends the existing
numeric strip with guarded record receivers. Its pre-pass recognizes `callk`
with a keyword constant and `put` with an `ldc` keyword writer inside the
region. For `put`, both planner passes also require the actual reaching
handle to be that constant. An SST field must have one to four candidates,
all agreeing on numeric kind and offset. The strip intersects the candidates
of all fields accessed through each receiver slot and guards that resulting
set. It refuses mixed array/record use of one receiver slot, record moves,
`:value` fields, and mixed typed-vector/record regions.

Both entry values and array/tuple elements (including `(bodies j)` in nbody)
must match the abstract tag and an eagerly bound layout word. Live keyword
constants must match the SST keys at entry. Each array/tuple read checks the
element before updating either the tagged or payload local. The existing
publication rules, including lazy joins, copy the tagged value back before a
real poll or exit. A payload pointer is used only during the current strip
invocation and is refreshed when its slot takes a new record. In-place quantum
refill runs neither Bender code nor GC.

Record `callk` charges one poll through the existing reservation, like `call1`
and `calli`. The numeric payload is read at each site so aliases see earlier
stores. `:f64` reads use the runtime's safe-NaN rule, and the other kinds reuse
the SST's `num_kind_load`/`num_kind_store`. A failed read or store does not
retire the original instruction or mutate its destination; the shared cold
exit publishes the current state and resumes boxed execution at that PC.

**Focused gate:** With `build/bender`, `build/bender.h`, and `build/libbender.a`
from a native-executor build, use `make NATIVE_EXECUTORS=1 test-native-record`
or run the C6 gate directly:
`BENDER_AOT_TEST_ROOT="$(mktemp -d)" sh test/suite-native-record-strip.sh`.
The runner checks positive and negative planner verdicts and emits nbody
without compiling or timing it. On arm64 nanbox with GCC/Clang and interrupt
polls, a small C harness compares VM and native results, remaining budgets,
and error/interrupt PCs. It covers NaN bit patterns, `:f32` rounding and
overflow, integer range exits, aliasing, receiver/key and FPCR guard misses,
and a runtime record with the same name but a different layout. It exercises
budget 2 and 3 latches, including collection after a budget 3 latch publishes
a record whose array element was overwritten. With only two polls available
for a two-call loop, the boxed body interrupts at the second `callk`.

The decoder treats `callk`'s receiver as a slot use even outside the strip.
The mixed-join fixture relies on that use to keep the record live and refuse
the strip. A local mutation omitting the use admitted the region and returned
the stale field value `17` instead of `42`; the tracked gate checks the
decoder use, planner refusal, and boxed result.

Local arm64 qualification admitted six `nbody-records` strips (one in
`offset-momentum`, three in `advance`, two in `energy`). The ≤ 33 G target
from §5.3 remains to be measured.

### 8.3 Collection at record stores

The AI-authored C5/C6 correction preserves the VM's collection point:
`JOP_PUT` performs the store, commits the store PC, and checks allocation
pressure before dispatching the next instruction. A record `callk` has
a poll but no collection check. A successful record store can be the
first GC checkpoint in a frame entered with pending pressure.

In record-enabled executors whose bytecode has a keyed `put`, the general
strip invocation tests `bender_native_gc_due()` once. A due result falls
through into boxed execution before borrowing payload pointers or
reserving polls. No instruction admitted into a strip changes the
pressure or thresholds; in-place quantum refill does not collect. The
opt-in resident typed-vector rewriter uses the same entry guard when it
would otherwise run ahead of a boxed checkpoint in such a function. The
boxed emitter checks at the original `put`, `puti`, scratch-array
construction, and potentially allocating call PCs, before any native
fast path or operand effect. This also preserves an earlier array store
or call that would collect before the record store. On a due result,
`NX_BOUNDARY` transfers directly to the VM at the original PC. The VM
dispatches that instruction once, with its original poll, error and
collection order; subsequent native entry starts at the next dispatched
PC and evaluates pressure again at its next checkpoint. No collection
runs with unboxed strip values or borrowed pointers live.

There is a separate boxed rule for `push`, `push2` and `push3`. Even with
spare stack space, the VM checks GC **after** publishing the arguments,
without `vm_commit()`. In the `early-push*` fixtures the saved frame PC
is still 0 at the first collection. A pre-push boundary incorrectly
changed it to 3. Instead, after the capacity guard and boxed stack writes,
the AI-authored emitter uses the existing post-effect collection and
epoch-invalidation helper, then exits to the VM at the next word. It
does not read cached slots after collection. The observer checks the
caller, pending argument count and values, saved PC and undebited poll
credit. The executor wrapper checks the continuation and next native
entry. With the `e08fc7499` tools and this runner, `early-push2` reaches
the call interrupt before collecting. The one-credit test also covers
the single push before array construction and the three-argument call.

The focused test attaches the generated executor to a real fiber and
charges the major threshold immediately before resuming it. A finalizer
observes the committed PC, boxed frame and already-stored value during
collection. It sees a store at PC 7 in `two-calls`, an earlier array
`puti` in `early-index-store` and an earlier C function call in
`early-call`. It also covers a dynamic record key, an invalid numeric
store, budget-2 and budget-3 interrupts, and forced native re-entry at
the instruction after the collection. The unpressured tests retain
their independent strip-entry and latch-root checks.

To rerun from the repository root with a matching native-executor
`bender`, `bender.h` and `libbender.a` already built:

```sh
logs="$(mktemp -d "${TMPDIR:-/tmp}/record-store-gc.XXXXXXXX")"
runtime=/absolute/path/to/matching/build
env NATIVE_EXECUTORS=1 BENDER_RUNTIME_BUILD="$runtime" BENDER_AOT_TEST_ROOT="$logs" \
  timeout 45s sh test/suite-native-record-strip.sh </dev/null >"$logs/fixed.log" 2>&1
```

Repeat with `BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1` in the environment
for heap verification. To reproduce the parent failure with the same
tracked fixture and runner, set `BENDER_RECORD_STRIP_TOOLS` to the
absolute `tools` directory of a `b85271481` checkout. The parent reports
zero collections before the first native latch interrupt; the VM arm
of the same test already observed collection at PC 7. The runner removes
its generated C and executable on exit. For normal project builds
`make NATIVE_EXECUTORS=1 test-native-record </dev/null` includes this test.

The loop test also covers the two minor triggers and scheduler-owned
refill below. It emits N-body without running or timing it.

The AI-authored light-frame correction uses the same record-enabled,
keyed-`put` scope. Both the internal body and VM-resume body test pressure
before `put`, `puti`, `push`, `push2` and `push3`. The store check
precedes both the static field arm and the record fallback in
`NX_TABLE_PUT`, including a dynamic key. The push check matters even
when argument staging fits the existing stack: the VM still checks GC
after pushing. The emitter follows closed light calls back to their
callers so argument pushes can still collect before calls into a store
body. A light-to-light call in an affected body defers to the original
call PC if pressure is due or the callee frame would grow the stack.
The VM then polls, installs the callee frame, and checks GC in its own
order. Existing allocating
constructors already have their own checks. The new guards neither
collect nor change the operand slots or argument stack. For a push, the
unwind publishes only the dispatch PC to `cx->exitpc`, leaving the last
commit in the frame. This applies to short stacks as well as pressure.

To reproduce the light-frame check with the same `runtime` and `logs`
as above:

```sh
env NATIVE_EXECUTORS=1 BENDER_RUNTIME_BUILD="$runtime" BENDER_AOT_TEST_ROOT="$logs" \
  timeout 35s sh test/suite-native-record-light-gc.sh </dev/null >"$logs/light.log" 2>&1
```

The runner builds only the fixture against the existing runtime. The
harness compares the VM, direct entry into the emitted light body, and
the descriptor's VM-resume entry. It observes major collection after a
record store, an earlier push, an indexed store, and a Bender call,
and confirms the mutation-free exit and next-PC re-entry. Unpressured
stores stay native, and a rejected store raises before collection.
Set `BENDER_RECORD_LIGHT_GC_TOOLS` to the absolute `tools` directory
of an `e08fc7499` checkout to reproduce the missing collection with
the same test. Heap verification uses the same environment flags as
the loop test. The light test requires interrupt polls; it does not
exercise minor pressure, scheduler refill, or general light-chain GC
timing outside the affected caller/callee scope. Record-free images
retain their existing lowering, including dynamically supplied receivers.

#### Forced light-frame exits

The AI-authored light unwind uses the descriptor's existing
`BENDER_NATIVE_DEFER_PC` opt-in for both the internal and VM-resume
entries. A forced VM exit sets the dispatch PC and unwind status;
the VM commits the frame PC if the dispatched instruction requires it.
An interrupt still commits its resume PC, and legacy descriptors retain
their eager unwind. Push bailouts share the same exit as other guards.

The harness starts one byte below the major threshold with enough
argument-stack capacity for all eight values. A preceding record
`callk` leaves a nonzero saved PC; the pushes leave it alone. The
eight-element `mkarr` is forced to the VM, where the allocation
crosses the threshold. The finalizer checks that the array is already
rooted in the destination slot, its arguments have been consumed, and
the saved PC is still the record read. A second fixture forces an
abstract `length` through the VM's noncommitting typed-vector probe
before `mkarr`. It checks both dispatch-only handoffs. Both fixtures
also check the pending argument values and the next-PC native re-entry.

Use the light-frame command above against a matching `29996091d`
runtime. Run normally and with `BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1`
and each of `BENDER_GC_ARENA=0` and `BENDER_GC_ARENA=1`. To witness the
parent failure, point `BENDER_RECORD_LIGHT_GC_TOOLS` at the tools from
`29996091d`: the first native `mkarr` collects with saved PC 5 (its
dispatch PC), whereas the VM collected with saved PC 1.

### 8.4 Saved PC versus dispatch PC

AI-authored follow-up to `c02716ca1`. The collector sees the last
`vm_commit()` in the frame, not necessarily the word about to run.
The opt-in `BENDER_NATIVE_DEFER_PC` bit in the existing `frame_contract`
field distinguishes these two PCs. The boxed and light emitters request
it for pressure-sensitive functions containing an explicit push. The
light-frame permission is independent; deferring a PC does not authorize
`LOAD_SELF` or an unguarded closure entry. Legacy descriptors retain
eager entry and exit commits. Older registries reject the new bit.

For these descriptors the dispatch register still identifies the next
unexecuted word. Neither entering at a pure word nor handing an unexecuted
push to the VM overwrites the last saved PC. A tripped poll still commits
the interrupt PC. Boxed call sites (including a record `callk`) and
non-abstract container reads publish their PCs. A VM fast abstract read
does not commit. The return trampoline and direct call edge recheck the
current caller's contract after collection, keeping the call PC in the
frame while dispatch proceeds at `call + 1`.

The tests in §8.3 include the following comparisons:

* At `c02716ca1` a nonzero light push committed itself. The loop ladder
  instead missed a preceding record read (saved 0, expected 3). A stack
  with one spare argument slot, one byte below major pressure, exposed
  push PC 3 instead of 0 on growth. Suppressing only commits at pushes
  still exposed PC 1 when the first native entry was a comparison.
* A rooted marker records distinct collection cycles. With scoped and
  global minor pressure due at `push3; push2`, both paths must expose
  three then five arguments, with saved PC 0 both times. The old native
  trace was 0 then 4. This case uses the default full-root scoped mode.
* `return-then-push` fits the child frame exactly. The next argument
  group that needs growth triggers a major. VM, flat trampoline and
  direct call edge all expose caller PC 4, twelve pending arguments and
  one remaining credit. The next call interrupts with fifteen arguments;
  resumption returns 15. The harness checks each edge status and rejects
  an unknown contract bit.
* The runner starts two processes with `BENDER_QUANTUM_REFILL=0` and
  `1`. In an owned turn, `two-calls` collects at store PC 7 with two
  credits, expires at the latch, and uses four polls after resuming.
  VM and native each account for two task runs; only the enabled run
  refills in place. The aliased record must finish at exactly 2.
* Independent review of `29996091d` exposed two more omissions. The
  AI-authored `next-before-push` case saw PC 0 instead of `NEXT` at 5.
  `strip-before-push` ran one iteration but exposed 0 instead of `PUT`
  at 6 when a later push grew the stack. The boxed ladder now commits
  `NEXT`. The outlined path records successful calls, stores and
  non-typed reads after exit-before guards. A tripped latch commits even
  on in-place refill. Vector batches skip individual words, so deferred
  descriptors use the scalar strip. N-body's three hot definitions have
  no explicit pushes and do not request this flag.
* The strip probe distinguishes a **completed** iteration followed by
  header refusal (three credits) from an ordinary forward exit (five).
  Both expose saved PC 6. In an owned turn, two credits expire at PC 8;
  both refill settings expose PC 8 at growth with one fresh poll spent.
* Inline tail return at `baf4010a6` keeps `CALL` through collection for
  both caller contracts. The finalizer checks the result in the caller's
  destination; only legacy frames then advance to `CALL+1`. The next 15
  arguments force growth after the return.
* At `546cae8b8`, a clear pressure gate and valid `maxstack` did not
  prove physical room. With only one spare slot, `early-call` omitted
  C-frame growth at `not`, and `strip-fma-push` skipped growth at
  `push3` (capacity 16, no native collection). The boxed call ladder
  now checks frame room, and outlined calls check the planner's nested
  headroom and any `math/fma` site before admission. With one byte left
  until major pressure, the FMA case collects after publishing `0 1 0`
  and before the call poll, with the last record lookup saved at PC 3.
* At `a09c3721b` the AI-run 1,000-step N-body probe showed all six
  strips admitted but zero exits from the first `advance` nest. The
  conservative logical bound (`argc + 8`) exceeded its physical slack.
  For C-only sites use the largest argument count, including FMA, plus
  `BENDER_FRAME_SIZE`; retain the nested bound for Bender calls. The
  tracked probe now requires both outer `advance` strips to execute
  1,000 times each and compares the two energy lines byte for byte.
* With `BENDER_NATIVE_TVEC=1`, `early-vector` exposed another elided
  growth: `CALL_I` on a tvec physically pushes its argument in the VM.
  At capacity 15 the native ladder skipped the collection at the next
  `PUT`. Refuse fused abstract calls without argument room before the
  poll. The observer checks the committed field value 7 and one credit.

#### Light-frame checkpoint cost (AI-authored)

Record-sensitive light entries use frame ABI 5 to acquire addresses of
the current VM's pressure fields. They pass the GC-view version to the
original `bender_native_frame_enter` symbol so mixed ABIs can link and fall
back before touching the context. Each existing checkpoint reads the fields
live, with the same major, scoped-minor and global-minor tests as
`maybe_collect` (`src/include/bender-native-gc-gate.h`). Pressure-oracle
builds use the original runtime probes. The emitter still hands a due
push/store to the VM at the same PC, and retains physical capacity and
poll ordering on call entry. On return it publishes the value at the
caller's saved `CALL`, then reloads the stack after any collection.

The focused differential is in `test/suite-native-record-light-gc.sh`.
It also checks a current emitted entry against the ABI 4 entry contract and
an ABI 4 context against the current runtime.
With an executor-enabled runtime built at `-O0`, run:

```sh
mkdir -p build/record-check
BENDER_AOT_TEST_ROOT="$PWD/build/record-check" CFLAGS='-O0 -DNDEBUG' \
  timeout 40s sh test/suite-native-record-light-gc.sh </dev/null
```

With a runtime and harness both compiled with `-DBENDER_GC_PRESSURE_ORACLE=1`,
set `BENDER_GC_PRESSURE_ORACLE=1` to check the actual diagnostic hook in
isolation.
