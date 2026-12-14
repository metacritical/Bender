# Records step 9: native record construction and typed field access

AI-authored design (2026-12-14), agent-written. It covers Goose #2 step 9 (`todos.md`) and the open follow-up "non-tail record construction in the light tier". Owner decisions that bind it:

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
- **(b) Module binding through an upvalue:** `ldu dst 0 S`, where all of these hold:
  - in the unit's thunk, slot S has exactly one writer;
  - that writer is the result of a `call` whose callee is `ldc <record/define cfunction>` and whose three pushed arguments are `ldc` constants (a name string, a bracket tuple of field symbols and kinds, a module string);
  - no definition in the unit has a `setu` to (thunk, S).

  This is exactly what `defrecord` expands to (`boot.ben:3277-3282`). The key K is computed by the same parser as `record/define`, so a malformed field list gives no entry. The site then fails as today.
- **(c) Everything else:** `var`, `:redef` (the load is a ref-cell `geti`, not `ldu` of the value), parameters, other units. No entry. A non-record callee must not become a per-call boundary, so (c) stays refused, as today.

The table also lists **every record type the program defines** (each K, with its fields, kinds and module). §2 uses that list.

`classify-call` gains one arm, placed before the "unresolved" fallback. If the callee writer is (a) or (b), it returns `@{:kind :record-ctor :tail bool :key K :via :const|:upvalue}` and is closed. The arm applies to `call`, `call1` (a one-field record) and `tcall`. A tail site with a known key skips the container attempt. The table reaches `plan` through a new option, `:record-bindings`. It is empty when `program-uses-records?` is false, so programs without records keep byte-identical selection and output (callgraph golden).

### 1.3 Guard

The record descriptor is bound per image: each K is interned at `native_init` (§2.2), giving `nxr_desc_K`. The site guard is `bender_record_type_unwrap(callee) == nxr_desc_K`. It is exposed to generated code as `bender_record_native_type_desc(Bender)`: an abstract tag check, a type compare and one load, about 6 instructions plus a call.

- **(a) `ldc` constant:** the identity is checked **once, when the descriptor attaches**, as the owner decided. The light descriptor records (constant index, K), and attach verifies it. The site has no per-call guard. Light descriptors have no attach-check list today (§12 deviation 1 replaced it with per-call guards), so C3 adds a small one. If the reviewer prefers not to add it, (a) uses the guard of (b).
- **(b) `ldu` module binding:** **per-call guard.** No attach-time value exists: the thunk has not run when the descriptor attaches, and the same definition can be closed over by several environments, lanes or reloads. This repeats `native-general-tier-design.md` §12 deviation 1, for the same reason. The guard costs a few instructions against a construction of 50 or more. Open question Q1 asks whether the reviewer accepts this reading of the owner decision.
- **Guard miss:** the code falls back to the existing dynamic path, `bender_record_native_ctor_admit(callee, …)`, and then to `NX_BOUNDARY(k)`. The callee is still a record, so this costs nothing in correctness. For a non-record value (only possible under (a) after an attach failure, which refuses the descriptor anyway) the result is a boundary.

### 1.4 Emission: admit → poll → construct → root → `nf_gate`

This goes in a new emitter module, `tools/native-gen-record.ben`, so that `native-gen-alloc.ben` does not grow. For `call A C` with N pushed arguments:

```c
{ Bender nxcv_ = s[C];
  if (f->stack_overflowed || f->stacktop > f->maxstack
      || f->stacktop - f->stackstart != N) NX_BOUNDARY(k);       /* VM raises arity/overflow */
  const Bender *nxra_ = f->data + f->stackstart;
  const void *nxrd_ = <guard> ? nxr_desc_K
                      : bender_record_native_ctor_admit(nxcv_, N, nxra_);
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
- **Inline construction (stage C4).** A new runtime helper, `bender_native_young_record(f, ytop, slab_class, obj_size, flags_word)`, bumps the fiber's young cursor. It builds exactly the header and the charge `bender_record_new` would (`gcalloc_inline_charge(BENDER_MEMORY_RECORD, obj_size, charge)`), like `bender_native_young_array`. On a NULL return the code calls `bender_record_native_ctor_new`. Birth stores take no barrier, as in `bender_array_n`. The stores use the static offsets checked at bind (§2.2).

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
- the type is on the malloc-large path (`slab_class < 0`);
- the registry is full or interning fails.

`native_init` calls it once per K and stores the results in `static uint32_t nxr_gw_K` (initialised statically to `UINT32_MAX`) and `nxr_desc_K`. Thread safety of this write is open question Q3.

**The guard (in `src/core/record_native.h`, which generated code includes):**

```c
#define BENDER_RECORD_GUARD_MASK 0xFFFF00FFu  /* id bits 16..31 | memtype 0..7; not YOUNG/ISOLATED/epoch (gc.h:41-60) */
static inline uint32_t bender_record_guard(const void *payload)   /* = bender_abstract_guard_word, masked */
```

- An ordinary abstract has `record_guard == 0` (`bender.h:1347-1351`), so its masked word is 0.
- Every live record has memtype 14 in its low byte.
- `UINT32_MAX` has bits 8..15 set, which the mask always clears. **So an unbound or refused entry can never match anything.** No separate "enabled" flag is needed.
- The static assert sits next to `bender_record_id` (`record.h:93`).

**Site table:** a site qualifies when its key is a constant keyword: `callk` / `call1` with an `ldc` keyword argument, `get`/`in` with an `ldc` keyword, or `put` with an `ldc` keyword key. For field name f, the candidates are the program's record types that have a field f:

- ordered first by the local type fact (§2.4), then by declaration order;
- capped at 4 entries; above that, the site gets no SST.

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
- Numeric kinds: `num_kind_load(KIND, p + off, 0, &out)` from `num_kind.h`, which native C already embeds, with a constant KIND that the compiler folds. A 0 result (a 64-bit integer past ±2^53) falls through to the probe, so the VM raises.

**Stores, by kind:**

- `:f64`: requires a number, then `memcpy`. It cannot fail otherwise (`num_kind.h:28-39`).
- Other numeric kinds: `num_kind_store(KIND, …) == NUM_KIND_OK`. The function checks before it writes, so a miss mutated nothing.
- `:value`: `if (!bender_gc_value_immediate(v) && vm->heap_strict_live) miss;`, then the store, then the barrier through an exported `bender_record_native_barrier(payload, v)`. That function is `bender_record_barrier` from `record_fast.h:31-38`; large records are excluded at bind. The light tier reads `cx->vm`. The loop executors use their existing VM pointer.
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
- **Why the payload pointer stays valid in the strip:**
  - the GC does not move objects;
  - a strip allocates nothing and runs no Bender code;
  - an object's type id never changes;
  - so the payload pointer and the matched entry are valid until the slot is written again.

  Each access therefore needs only the offset. Values are still re-read at every access, as for arrays.
- **Reads:**
  - a `:f64` read is `double v; memcpy(&v, p + off, 8)`, then the safe-NaN canonicalisation of `bender_wrap_number_safe`, so the C double holds exactly the bits the VM would box;
  - `:s32`/`:u32` and smaller integer fields read into the strip's int lane (`native-loop-strip-int.ben`);
  - `:s64`/`:u64` reads exit before the PC when the value is past ±2^53.
- **Writes:**
  - a `:f64` write from a C double is a plain store (no barrier, no failure);
  - an integer-kind write goes through `num_kind_store_integer`'s range test, else an exit before the PC;
  - `:value` writes are not in strips in v1: they exit to the boxed op, which still has the SST arm.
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
- **Use:** facts only order and narrow the SST. **v1 never drops a guard,** even for `:proven`. The win would be one compare, and keeping the guard keeps one code shape for every source. This follows review findings 12 and 13 of the general-tier design: interprocedural facts are guarded, not hard.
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
- **Tier-A record slots** (`records-design.md` §10 N2, `callgraph-tier-a-record.ben`) are **deferred**, not dropped. If B2 makes Tier-A loop kernels light bodies, a record parameter becomes a tagged parameter plus an entry guard against the SST guard word, with the raw payload in a C local. The bind and guard machinery here is the same, so N2 reuses it.

## 3. Exactness

| Concern | Rule |
|---|---|
| Errors | Every arm misses by falling through to today's path (probe, container path, boundary), so the VM raises with its own message and stack. Misses: not a record, a different type, unknown field (no SST entry), s64/u64 past ±2^53, rejected numeric store, `:value` heap store under a live strict heap, large record, unbound or refused key. The existing `suite-native-record-frame.sh` error and stack-trace diff is extended to SST sites and the non-tail constructor. |
| Constructor errors | Arity is checked statically against the pushed count, so a mismatch is a boundary. Numeric arguments are validated before the poll, so a rejection is a boundary and the VM raises. The constructor never raises in native code. |
| Redefinition | SST entries are keyed on the object's own type id, so they are correct for any binding state. A changed `defrecord` interns a new id, and old instances miss and go to the probe. Constructors: (a) is checked at attach, (b) is guarded per call; `var`/`:redef` are never admitted (1.2c). |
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
| C2: SST in light frames | mk −35..−45%, bt −20..−30%, lru −15..−25% | mk-records improves < 20% → find the remaining cost before going on |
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
| C1 | Runtime binding and guards | `src/core/record_native.c` (~200), `src/core/record_native.h` (~80, included by generated C); `bender_record_native_bind`, `bender_record_native_type_desc`, `bender_record_native_barrier`; Makefile, `meson.build`, amalgamation (appended at the end) | `test/c/test-record-native.c`: bind is idempotent, the thunk's later `record/define` gives the same id, layout mismatch and large type give `UINT32_MAX`, `UINT32_MAX` never matches a record or an ordinary abstract, static assert on the mask. Nothing emitted yet, so golden is identical. |
| C2 | Binding table and SST in light frames | `tools/native-record-bindings.ben` (~250), `tools/native-record-sst.ben` (~300), `tools/native-record-facts.ben` (~80); one call each from `native-gen-frame.ben` / `native-gen-ops.ben`; bind table in `native_init` (`callgraph-native-lib.ben`, a few lines) | New fixture `test/fixtures/native-record-sst.ben` plus a script, with every miss in §3 (a wrong type at an SST site, tvec and ordinary abstract receivers, unknown field, s64 past 2^53, `:u8` range, NaN payload, strict-heap `:value` store, a 600-byte record), compared with the VM including stack traces; mutant: SST guard forced true, and the suite must fail. |
| C3 | `:record-ctor` classification | `tools/native-gen-record.ben` (~200; moves `emit-record-ctor` out of `native-gen-alloc.ben`); `native-gen-select.ben` +1 arm | `lru-put` light in `native-light.txt`; constructor errors (arity, numeric) under VM identity; a `:redef` binding and a `var` binding stay refused; a non-record `call` stays refused. |
| C4 | Inline young record construction | `bender_native_young_record` in `record_native.c`; emitter in `native-gen-record.ben` | Allocation counts (`BENDER_ALLOC_COUNT`) equal to the VM's; `BENDER_GC_VERIFY` and nursery-oracle runs of the fixture. |
| C5 | Loop-ladder SST | `loop-executor-record.ben` (calls `native-record-sst`) | Micro probe; `suite-native-record-frame` loop half. |
| C6 | Strip `:rec` receivers | `tools/native-loop-strip-record.ben` (~400); one hook in `native-loop-strip-plan.ben` and `native-loop-strip.ben` | Strip exactness fixture (NaN bits, `:f32` rounding, integer range exits, a type change between iterations, interrupts at the latch with budgets 2 and 3); nbody-records count of strips > 0. |
| C7 | `todos.md` and `records-design.md` status | docs | – |

**Cross-platform requirements:**

- Every runtime addition is portable C99.
- The guard is a `memcpy` load, as `bender_abstract_guard_word` already is.
- MSVC and GCC builds compile `record_native.c` through the existing source lists.
- Generated C uses no extensions beyond those the strips already use.

## 7. Open questions for the strong-tier reviewer

1. **Q1, guard for upvalue bindings (1.3).** Is a per-call `bender_record_native_type_desc(callee) == desc` guard for (b) an acceptable reading of "def constants get an identity check at attach time"? The alternative is a per-closure-environment one-shot latch. It is cheaper by about 5 instructions per construction, but it is mutable state shared between lanes.
2. **Q2, eager interning at image init.** Interning every program record type in `native_init`, before the thunk runs, registers types the program may never construct. It is observable only through the type-id budget (65,535; `BENDER_RECORD_MAX_TYPES`). Acceptable, or should binding be lazy, on the first miss under the registry lock with a release store?
3. **Q3, thread safety of `nxr_gw_K`.** Is `native_init` guaranteed to run once per process before any lane thread runs native code? If not, the binding should be written with release/acquire through `BenderAtomicInt` (which is 32-bit, so it fits), or done under the registry lock with a "bound" byte.
4. **Q4, SST cap and order.** Is a cap of 4 entries with declaration order right? A field name shared by more than 4 types in one program (`:x`, `:value`) loses its SST entirely; per-site receiver profiles (`vm_profile_receiver`) could order the entries under PGO. Should that be in scope?
5. **Q5, keeping guards with `:proven` facts (2.4).** Is it right to keep the guard even for a local construction fact, so that the shape stays uniform? The alternative is to drop the abstract tag check and the guard where the slot's nearest writer is the constructor of the same block.
6. **Q6, strip `:value` fields.** Should `:value` reads (a `:rec` slot that yields another record, for example a linked walk inside one loop) be in C6, or left to the boxed ladder? nbody does not need them.
7. **Q7, Tier-A N2 deferral (2.5).** The probe shows the strips reach port speed for nbody. Does the reviewer agree that the N2 plan in `records-design.md` §10 is deferred until B2, not dropped?
