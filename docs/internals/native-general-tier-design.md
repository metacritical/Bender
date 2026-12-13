# General native tier: tagged-value ABI, resumable native loops, speculation, and whole-program shape analysis

**AI-authored design document (agent-generated). Revision 2, 2026-12-13.** Step 1 is implemented on `perf/native-gen-step1` (see "Step 1 implementation notes" at the end); everything else is not.

The project owner set the goal: Bender should be as fast as Julia and approach C/Rust on the extended (Benchmarks Game style) suite, while staying a safe dynamic language with an embedded VM. The owner also set the to-do items covered here (B1, B2, B3 and S1–S3 of `todos.md`), the order "design doc, then strong-model review, then implementation", and the decisions recorded in §9. The design, the probes and every estimate are agent work.

Labels: **[H]** marks a hypothesis. **[M]** marks a measurement, with its source given. Facts checked in code carry file references.

**Revision 2** follows an independent strong-model review of revision 1 (`d1189bbb5`); the review's probes are in `/private/tmp/ngen-review/`. That review rejected Step 1 as written. This revision:

- redesigns Step 1 around an inline light-frame direct call, tail-call lowering and a hard depth cap;
- re-derives every estimate from an agent-built probe of that core, measured in instruction counts (§6.1, evidence in `native-general-tier-evidence/`);
- answers each review finding in §11.

Base: master `94732d1e2`, worktree `/private/tmp/bender-ngen`, branch `design/native-general`. The source is the same as `c1c493ca2`, where the panel was measured; `94732d1e2` only adds `todos.md`.

---

## 0. Summary

Bender already has the two halves of a general native tier. What it lacks is a cheap way to join them.

- **Tier-B frame executors** (`tools/loop-executor*.ben`, the `nx_N` functions in generated `native.c`) work on boxed VM frame slots, so no deopt metadata is needed.
  - They can be entered at any PC whose bit is set in the region mask, and they leave with `NX_EXIT(pc, …)`.
  - They have inline fast paths for array and buffer index, in-range `put`/`puti` (`loop-executor.ben:650-690`), and keyword table reads with a slot hint.
  - They have direct framed native-to-native calls (`native_call_edge.c`), and static continuation edges are already selected by default (`callgraph-executors.ben:302-326`).
- **What blocks whole programs:**
  - **Admission.** `lds` is not accepted. Straight-line functions need PGO call counts. `tcall` is a boundary (`loop-executor-plan.ben:24`).
  - **The cost of the native call protocol.** The review measured that `bender_native_edge_call`, `native_call_enter_impl`, `funcframe`, `ret_pop`, the poll-cache refill and TLS lookups cost about 250 instructions *more* per call than the VM's inline CALL/RETURN. A probe that only admitted the tree functions onto that protocol made binarytrees 16 execute 20–35% *more* instructions. Wider admission alone is a regression.
- **Tier-A typed kernels** produce near-C code for numeric leaves. They cannot be preempted, so loops are refused, and they refuse any type outside a numeric/pointer ABI set.

**The design.** Tier-B becomes the native tier for all functions. Three things are added:

1. **A light-frame calling convention.** A known callee gets a direct C call with an inline real-frame push, a register return, and unwinding by plain C returns (§2.4).
2. **Register promotion with exit stubs.** Tagged values are written through to frame slots, and unboxed values live in C locals. Every exit has a generated stub that boxes the locals back into the frame; this stub is also the deopt metadata.
3. **Static shape facts and specialised copies.** S1/S2 compute facts, and S3 produces copies per argument shape with typed internal entries.

The exit stubs also make loops resumable (B2) and let profiled speculation exit safely (B3).

**Measured core [M, `native-general-tier-evidence/results.txt`].** An agent-written probe of the Step 1 core runs binarytrees 16's `bottom-up-tree` and `item-check` with inline light frames. It includes the real frame push, write-through, polls, the GC gate, barriers, guards and a direct allocator call. Results:

- 16.0 G instructions (−41.5%) in the tagged generic form, against 27.44 G for the VM;
- 14.9 G (−45.5%) with a typed copy (`double` depth and `double` `item-check` return);
- cycles fall by 42–45%, and the output is byte-identical.

**What B and S cannot do alone [H].** After Step 1 the probe's profile is about 40% native bodies, 20% allocation and 25% GC. The allocation and GC share is roughly 400 ms of binarytrees' panel time, against Julia's best of 227 ms for the whole run. Parity on the allocation rows therefore needs the GC track. The owner has decided that nursery pages plus bump allocation come first; §6.10 states the interface this design needs from it.

---

## 1. Starting evidence

### 1.1 Panel and profile (supplied with the brief; measured 2026-12-13 on `c1c493ca2`, quiet machine)

| Program (panel input) | Julia best ms | C ms | Bender native ms | Native-binary profile |
|---|---:|---:|---:|---|
| binarytrees (16) | 227 | 244 | 1566 | ~65% `run_vm` + `bender_fiber_funcframe`, ~25–30% GC/alloc |
| merkletrees (16) | 382 | 326 | 1773 | ~65% `run_vm`, ~25–30% GC/alloc |
| lru (1000 10000000) | 832 | 338 | 5710 | ~30% `run_vm`, ~25% `bender_dict_find`/`bender_hash` |
| sha256 (400) | 619 | 197 | 1314 | ~95% native code already |
| nbody (8000000) | 736 | 328 | 1246 | — |

### 1.2 Refusals and hot shapes (agent probes on this worktree)

`bender --aot <prog> --no-auto-pgo --native` reports Tier-A refusals:

- "return type not proven" and "param type not in the ABI set: unknown/any" in every tree and lru helper;
- "slot s3 mixes nil/long/array" in `make-tree`;
- "branch condition is number not bool" in `get-hash`;
- "loop requires resumable VM quantum polls" in every `main`;
- "zero-arity thunk" for the module thunk, which runs once and is irrelevant.

Tier-B admits each `main`. Even with `BENDER_EXECUTOR_LEAF_MIN_CALLS=0`, the tree functions stay `eligible=false` because of `lds`.

The review adds that hot paths end in **tail calls**:

- `bottom-up-tree`'s leaf is `(tcall array/new-filled)`;
- `lru-get` ends with a tail-called array index;
- `lru-put` tail-calls `push-back`.

`tcall` is a boundary op, and `ret_pop` refuses non-`ret` words and TAILCALL frames (`native_return.c:47-63`). So any stop unwinds the whole edge chain.

### 1.3 Existing machinery reused, not redesigned

| Piece | Where | Reused as |
|---|---|---|
| Frame executors, per-PC entry, `NX_EXIT` | `tools/loop-executor*.ben`, `vm_native_attach.h`, `vm.c:597-652` | Body emitter; VM↔native entry protocol; resume labels |
| Native put/puti, static continuation edges | `loop-executor.ben:650-690`, `callgraph-executors.ben:302-326` | Already default-on; kept |
| Direct framed calls | `native_call_edge.c:104-168`, `native_call_enter_impl` (`vm.c:474-568`) | Semantic model for light frames; the generic fallback for unproven callees |
| Bytecode-word verification | `bender_native_revalidate`, `native_registry*.c` | Attach-time proof that native code matches its funcdef; now also covers constant callee identity (§2.4) |
| Strip cold exits | `native-loop-strip.ben:176-195` | Template for exit stubs |
| Lazy virtual frames and materializers | `native_fib_rec.c`, `native_rec_runtime.h`, `native-recursive-executor-design.md` | Materializer pattern; Step 9 |
| Tier-A per-op lowering, strict FP | `callgraph-tier-a*.ben` | Unboxed arithmetic and comparisons |
| Keyword field read with slot hint | `loop-executor.ben` S3-lite | Table inline cache |
| Record native probes | `tools/loop-executor-record.ben`, `record_fast.h` | Record access when the type is unproven |
| PGO rows | `callgraph-profile.ben:67-208` | Soft facts (§4.4) |
| Native activation v2 | `native_activation_v2.*`; `NV2_FRAME_ENTER`/`POP` at `fiber.c:923,1165`; `ev.c:1084` | Kept and respected: light frames fall back when it is active (§2.4) |

---

## 2. B1: the tagged-value native ABI

### 2.1 Value representation

Generated code uses the runtime `Bender` type unchanged.

- On x86-64, arm64 and riscv64 the default is `BENDER_NANBOX_64` (`bender.h:341-363`). Non-Apple arm64 shifts pointers by 2, which the inline helpers in the generated prologue already handle.
- `BENDER_NANBOX_32` is also 8 bytes and is supported.
- `BENDER_NO_NANBOX` (16 bytes, a debugging configuration) keeps today's executors only. The owner approved this (Q9).
- Unboxed C representations:
  - `double` for numbers;
  - `int32_t`/`int64_t` only under Tier-A's exact-integer guards;
  - `bool` for proven booleans;
  - raw heap pointers (`BenderArray*`, record payload) only while the tagged value is also held in a frame slot (§2.5).
- **Only unboxed values and unboxed returns may live solely in C locals.** Every tagged value is written to its slot.
- Records are `BENDER_ABSTRACT` values. They are tested by the header discriminator plus the type id (`records-design.md` §1).

### 2.2 Entry points

Each native function body `F` has:

1. **VM entry (XEP)**, the existing executor signature `BenderNativeStep nx_F(BenderFiber*, BenderFuncDef*, uint32_t **pc)`. It can be entered at any PC in the mask. At PC 0 it may select a specialised copy by argument tags (S3).
2. **Internal entry (IEP)** per copy: `RET nf_F_k(NfCtx *cx, A0 a0, …)`, called only from native call sites that proved or guarded the callee and its argument shapes. The caller has already pushed the callee's light frame.
3. **Resume labels**: the existing per-PC labels, reached through the XEP switch after an unwind.

```c
typedef struct NfCtx {
    BenderFiber *f;          /* current fiber; stable within a chain */
    BenderVM *vm;            /* &bender_vm, read from TLS once per XEP */
    BenderNativePollCache poll;
    uint32_t status;         /* 0 running; NF_UNWIND_VM / NF_UNWIND_INTERRUPT */
    uint32_t depth;          /* native C nesting depth (hard cap, §2.4) */
} NfCtx;
```

**No TLS per call (finding 10).** The probe's profile still shows `_tlv_get_addr` coming from runtime helpers. The helpers that native code calls per op get variants that take the VM explicitly:

- the GC gate (`vm_gc_due_at(vm, f)` is already parameterised; add `bender_native_collect_vm(vm, f)`);
- the barrier slow path;
- allocation (`bender_gcalloc_inline_charge_vm`);
- the poll refill;
- table probe slow paths.

They go in a new `src/core/native_vm_helpers.c`, so `gc_barrier.c` and `gc_alloc.c` gain only thin wrappers.

**Telemetry stays at the XEP** (finding 15). IEPs have no per-call counters. Per-copy exit counters are incremented only in exit stubs, which are cold.

### 2.3 Identity contract

These must stay identical to the interpreter, and the differential tests in §7 enforce it:

- output, return and error values;
- error messages and stack traces, including "(tail call)" markers;
- signal, yield and `ev` semantics;
- poll placement and count (one per call edge and per taken backward jump), with interrupts resuming at the same PC;
- strict IEEE results.

These may differ, as they already do between the VM and today's executors:

- GC timing, and therefore when weak tables are cleared and finalizers run;
- counters;
- `debug/stack` slot contents observed *during* native execution. The owner accepted this (Q2): frames are VM-exact after any error, yield or interrupt, and the debugger and profiler disable native entry.

### 2.4 Light frames

A light frame is a real VM frame (`BenderStackFrame` header plus `slotcount` slots), pushed by inline generated code from facts proven at compile time and re-proved at attach time.

**Per-VM native-calls-allowed word (finding 6).** `vm->native_calls_ok` is non-zero only when all of these hold:

- the continuation switch is on;
- `profile_table == NULL`;
- no closure has TRACE set (a count of traced closures, maintained where TRACE is set or cleared);
- no fiber has BREAKPOINT (a count);
- NV2 is not enabled (`NV2_FRAME_ENABLED()` is 0, finding 7).

The runtime recomputes the word whenever one of these inputs changes. A light call tests one load. If the word is zero, the site uses the generic `bender_native_edge_call` path, or exits at the call PC. Either way, `native_call_enter_impl`'s full checks (`vm.c:487-500`) and NV2's `funcframe` route apply unchanged.

**Callee identity (finding 11; owner decision "keep the redefinition check").**

- **Self calls through `lds`** need no check: the frame's own function is the callee.
- **`def`/`defn` callees** are compiled into the caller's bytecode as constants; the review's probe `redef.ben` shows this. A later redefinition does not change the caller's constant, so the interpreter keeps calling the old value too. Identity is therefore checked **once, when the caller's descriptor attaches.** The descriptor records, for each light call site, the constant index and the expected callee descriptor. Attach verifies that `constants[k]` is a function whose `def->native_code` is that descriptor (and has been verified). There is no per-call guard, and no dependence on the epoch (finding 14).
- **`var`/`varfn`/`:redef` bindings** are loaded per call (from an upvalue or ref cell). They keep a per-call guard: `checktype FUNCTION && def->native_code == &desc && def->native_verified == &desc`. On mismatch the call goes through the generic edge.

**Call sequence** at `call dst callee` in `F`, calling `G` (fixed arity, no `NEEDSENV`, no vararg, struct or named args; all proven at compile time and re-proved at attach):

1. Test `vm->native_calls_ok`.
2. Poll, using the cached poll as `JOP_CALL` does. On a trip, call `bender_native_quantum_trip_vm(vm, f)`, which tries the VM's own uncontested in-place refill. If it declines, exit at the call PC with INTERRUPT.
3. Check depth and capacity:
   - `f->stack_overflowed` and `f->stacktop > f->maxstack` exit, so the VM raises its own errors;
   - `++cx->depth > NF_DEPTH_MAX` unwinds (below);
   - if `f->stacktop + FRAME + slotcount(G) > f->capacity`, the slow path calls `bender_fiber_setcapacity`, **which may realloc `f->data`** (finding 5).
4. Commit the caller PC into its header. Tagged values are already in slots (write-through).
5. Push: write the header (`prevframe`, `func`, `pc = G.bytecode`, `env = NULL`, `flags`), the arguments, and nil for the remaining slots; then set `f->frame` and `f->stacktop`/`stackstart`. This is `funcframe`'s work for this shape, without its arity and vararg branches.
6. Call `r = nf_G_k(cx, args…)`. Then **re-derive `s = f->data + f->frame`** (finding 5) and test `cx->status`. If it is set, jump to this site's exit stub.
7. In `G`, on return: pop inline (`stacktop = stackstart = frame; frame = prevframe`) and return `r` in a register. The caller writes a tagged `r` through to `dst`, then runs the post-call GC gate (§2.5).

**Rule (finding 5): no pointer into the value stack survives a call or safepoint.**

- The stack can move through realloc (`fiber.c:848-860`) or shrink (`gc_stack_shrink.c`).
- Generated code keeps slot *indices*. It recomputes `s` from `f->data + f->frame` after every call, safepoint and runtime helper that may grow or shrink the stack.
- Raw *heap* pointers (arrays, records) are unaffected, because the heap does not move.
- The probe follows this rule.

**Unwinding.** Unwinding happens on a failed guard, a VM-owned error, an unsupported op, a declined poll refill, the depth cap, or a boundary hand-over.

1. The innermost stub boxes its unboxed locals into its own slots, sets its PC to the exit PC, sets `cx->status`, and returns.
2. Each caller sees the status after its call and runs its own call-site stub. Its PC stays at the call PC.
3. The XEP returns `BENDER_NATIVE_VM`/`INTERRUPT` with `*pc` at the innermost exit.
4. The VM resumes the innermost frame. When that frame returns, `JOP_RETURN` delivers the value to the caller at call+1, and `vm_native_reenter` re-enters the caller's executor there.

This is the model `native_call_edge.c` already uses ("interrupts unwind by plain C returns").

**Depth cap (finding 9).** `NF_DEPTH_MAX` is a hard constant: 512 [H, to be tuned by measurement]. C-stack headroom is *not* inferred from stack bounds, which are undefined for Windows malloc'd fiber stacks, lanes and host threads. The cap times the largest emitted frame size must fit the smallest C stack the runtime creates, and an MSVC test checks this at recursion depth 100,000. Exceeding the cap unwinds, and the VM continues the recursion without C recursion. New native chains then start from `run_vm`, so C-stack use stays bounded.

**Tail calls (finding 2).**

- Self tail calls are already loops (`compile_selftail.c`).
- `tcall` to a **known native callee `G`** pops `F`'s frame, pushes `G`'s frame in the same place with the TAILCALL flag set as `JOP_TAILCALL` does, and returns `nf_G(cx, …)` from a C tail position. The design does not rely on the C compiler turning that into a jump. Each native tail hop counts against `NF_DEPTH_MAX`, so a mutual tail-call loop unwinds to the VM's constant-space `JOP_TAILCALL` instead of growing the C stack.
- `tcall` to a **known cfunction** is a boundary call (§2.7) followed by return of its value. The leaf's `(tcall array/new-filled 2 nil)` is lowered to a direct constructor call guarded by cfunction pointer identity (`cfun_array_new_filled`, argc 2, natural int count).
- `tcall` of a **container index** (`lru-get`'s `(node 1)`) is lowered to the inline index read plus return.
- Anything else is a boundary exit, as today.
- Because native tail calls return through C, `ret_pop`'s TAILCALL refusal does not arise on the light path.

**Status channel.** `cx->status` costs one L1 load per call and also works for unboxed `double` returns. Do not return 16-byte structs: MSVC returns them through a hidden pointer.

### 2.5 GC interaction

Facts:

- The collector does not move objects.
- **The C stack is never scanned.**
- `bender_gcalloc` never collects. Collection happens only at explicit safepoints: `maybe_collect`, `bender_collect`, and anything that re-enters the VM.
- **The fiber value stack does move** (finding 5).

Rules:

1. **Write-through.** Every tagged value is stored to its slot when it is defined, and reads use a C copy. After any call or safepoint, `s` is re-derived (finding 5). Callers' slots cannot change under a callee: `NEEDSENV` functions keep today's lowering without promotion.
2. **Unboxed values live only in C locals.** They are written to slots by exit stubs and by full write-back before boundary calls.
3. **Raw heap pointers** are legal only while the slot holding the tagged value is live.
4. **Safepoints.** An inline `vm_gc_due_at(vm, f)` follows each call return and each allocation, where the VM would run `maybe_collect`. When a collection is due, `bender_native_collect_vm(vm, f)` runs **in place**: every reference is in some light frame's slots. Afterwards native code re-derives `s`, because a collection may shrink the stack (`gc_stack_shrink.c`).
   - **The epoch does not move on every collection** (finding 14). Attach-time identity checks make constant callees independent of the epoch, and `var`-bound callees use a per-call guard that also does not read the epoch.
   - The existing executors' epoch rule (`bender_native_alias_after_call`) stays for their own caches. The light path does not depend on it.
5. **Barriers.** Every heap store into an existing container uses `bender_gc_barrier_value`. Stores into an object created in the same native region with no safepoint since its birth may skip the barrier, proven locally. A store into a container that may be shared under strict procs can panic, so the PC is committed first.
6. **Allocation accounting** is identical to the VM's: same constructors and same charge.

### 2.6 Inline fast paths

Every guard has a miss path that exits before the PC.

| Operation | Generic copy | With S2 facts (inside IEPs only, §5.3) |
|---|---|---|
| Array/tuple index, `get`/`in` | tag, int, bounds, load (as today) | drop the **tag** check; **keep bounds checks** unless the length fact is local (the same function created the object and no call intervenes) |
| `put`/`puti` | already native in range (`loop-executor.ben:650-690`); add barrier-elision proof | as left |
| Record field | `bender_record_native_get` probe | offset load for a proven record type (tag and id checks dropped inside the IEP); a numeric field stays unboxed |
| Keyword table get | slot-hint cache (S3-lite) | per-site `(capacity, index)` cache when the key set is closed |
| Number-key table get | inline hash plus one probe; slow path through the VM-parameterised helper | — |
| Small `mkarr`/`mktup`, guarded `array/new-filled 2` | direct constructor call (Step 1); inline bump through the GC-track interface (§6.10) once it exists | — |
| Truthiness | `x != nil && x != false` | one compare for a proven `T|nil` |
| Arithmetic | tag check, unboxed op | no check when proven |

### 2.7 What calls into the runtime

- **Slow paths.** Stack growth, collection, the barrier for heap values, table probe misses and resizes, allocation refills. All are VM-parameterised (§2.2).
- **Boundary calls to arbitrary cfunctions.** Commit the PC, write back *all* unboxed locals so the frame is VM-exact, then `bender_fiber_cframe`, the call, `popframe`, and the GC gate. After the call, **re-derive `s` and every value read from slots** (finding 8).
  - A **panic** longjmps past native C frames. The frames on the fiber are a correct VM state.
  - A **longjmp-style suspension** (`bender_await`, signals) also leaves VM-exact frames. On resume the VM continues at call+1 and re-enters executors there.
  - A **swap suspension** (`bender_suspend_swap`, `vm.c:3740`) freezes the C stack and later resumes the native C frames in place.

  Boundary calls therefore treat their return as "the world may have changed": the fiber stack may have moved, a collection may have run, and `native_calls_ok` may have flipped. The code re-derives all three. If the frame's func or PC no longer matches what it committed, which a debugger could cause, the call unwinds instead of continuing.
  - The `native_leaf_call.c` list stays as the "known non-yielding, non-panicking for proven args" set, which may skip the full write-back.
- **Counters across longjmp.** A panic longjmps through native C frames. They must hold no non-GC resource. `cx` lives on the C stack and dies with it. Any per-VM counter a chain touches is reset through the activation-v2 unwind hook that `bender_signalv` already calls.

### 2.8 Fibers, `ev`, threads

- One VM per thread. `cx->vm` is read once per entry.
- Native code never switches fibers itself. `resume`, `ev/*`, channel ops and `yield` are boundary calls or VM-owned exits. Native code never calls `bender_fiber_yield`.
- Light frames build on native activation v2 rather than replacing it. When NV2 is enabled they step aside (§2.4); NV2's own frame accounting covers the generic path.

---

## 3. B2: native loops with resumable polls

Tier-A refuses loops because "a C loop cannot yield a VM quantum and later resume" (`callgraph-native-lib.ben:129-139`). Tier-B loops over boxed frames, and its strips loop over unboxed locals with cold exits.

- **Back-edge poll.** Every taken backward jump uses the cached poll. On a trip, the code first tries the uncontested in-place refill (`bender_native_quantum_trip_vm`). If that declines, the back-edge exit stub boxes the loop's unboxed values, sets the PC to the *unexecuted backward jump* (the strip rule, with `RESUME_NO_USEVAL | RESUME_NO_SKIP`), and unwinds with INTERRUPT. On resume the VM re-enters at that PC through the resume prologue (`vm.c:2347-2360`).
- **Poll batching.** The strip's chunked accounting is reused for counted loops.
- **Tier-A loop kernels** are emitted as unboxed light-frame bodies. With the owner's decision to retire the `%boxed` wrapper route (§9), every natively compiled function stays an ordinary `:function`.

Nothing is refused merely for having a loop. A non-modelled op exits at that op.

---

## 4. B3: speculation and deopt

### 4.1 Model

There is one mechanism: **exit before the PC through a generated stub.** A deopt is an exit whose guard was speculative. Native code is compiled from the same bytecode with the same slot layout, and tagged values are written through. So "rebuilding the frame" means boxing unboxed locals into their own slots, plus pushing frames for inlined callees (§4.5).

### 4.2 Deopt metadata

For each exit `e`, the emitter records:

- `pc(e)`;
- `unboxed(e)`: slot, C local and representation;
- `inlined(e)`: the inlined activations;
- `pending(e)`: arguments pushed for an unexecuted call.

It emits a straight-line cold C block per distinct (PC, set):

```c
nx_exit_37:
    s = f->data + f->frame;              /* re-derived: the stack may have moved */
    s[4] = bender_wrap_number(d4);
    s[6] = bender_wrap_boolean(b6);
    NF_EXIT(37, NF_UNWIND_VM);
```

The same data goes into `-native/native-exits.jdn`, a build artefact used by golden tests.

### 4.3 Hard facts, soft facts, guard placement

- **Hard facts** are used without a guard.
  - *Local* hard facts come from the function's own ops: `mkarr` yields an array, a length known from a constructor in the same function.
  - *Interprocedural* hard facts come from S2. They may remove **only tag checks**, and **only inside IEPs** reached from proven call sites (finding 12).
- **Soft facts** come from profiles or S2 likelihoods. They get a guard and an exit.
- **Guard placement:**
  - parameter guards at an IEP only for unproven callers;
  - use-site guards at the dominating first use;
  - hoisting only across effect-free code (nothing is ever replayed);
  - load guards after heap loads;
  - per-call identity guards only for `var`/`:redef` callees (§2.4).
- **Deopt storms** (owner: disable per process; finding 15). Each speculative copy has a per-VM enable bit and an exit counter in per-VM storage (`vm->native_copy_state[]`, indexed by a copy id assigned at `native_init`), **not** in the `const` descriptor. Threads have separate VMs, so a plain store is race-free within a VM. If copies were ever shared across VMs, the bit would be an atomic.
  - If exits exceed `max(64, entries/64)`, the XEP stops selecting that copy for the rest of the process.
  - A JIT (A3) could read the same counters later.

### 4.4 Interaction with PGO (A4)

Existing profile fields (`callgraph-profile.ben`) supply:

- per-parameter type masks;
- `:elems`;
- per-PC receivers;
- `:keysets`, `:shapes`;
- ranges and signatures.

The owner approved one format bump (Q6), which forces re-profiling once, for:

- `:lens`, a small histogram of array/tuple lengths per receiver PC and per parameter;
- record type identity as the `(module, name, fields)` key.

Without a profile, only hard facts and a few static likelihoods are used.

### 4.5 Inlining with frame reconstruction

Native-only inlining applies to small single-target callees (at most about 40 instructions, no `NEEDSENV`, closure value available as a constant or in a slot). The stub pushes the callee frame and writes its slots, as the `f_write_j` materializers do. A body containing a boundary call is not inlined.

### 4.6 Copies

Every copy exits into the **same generic bytecode** at the same PCs. Specialisation never changes bytecode, the debugger view or stack traces.

---

## 5. S1–S3: whole-program analysis

### 5.1 Where it runs, input, cost

- **Where.** A new callgraph phase, `run-flow`, runs after `run-inference` and before emission. Results go into `callgraph-state.ben` as `flow-facts` and into `-native/native-facts.jdn`.
- **Input.** The disassembled funcdefs already used, the static call map, hints, and profile rows. It builds a CFG per function over the disasm. Reachable `boot.ben` functions are analysed. Cfunctions use hand-written summaries in `flow-core.ben` (arity, result shape, effects). An unsummarised cfunction returns top and escapes its arguments.
- **Cost.** The owner has said build time and binary size do not matter (parallelise; trim later). There is no budget cap. A per-program step counter still guards against runaway: past a very large ceiling the remaining functions fall back to today's `infer.ben` results, which are coarse but used only as guarded contracts (§5.3). The build always finishes. Analysis time is reported in the build log so it can be trimmed later.

### 5.2 S1: control-flow analysis

- **0-CFA.** One abstract closure per funcdef. Function values flow through:
  - slots, parameters and returns;
  - upvalues (keyed by funcdef and env index);
  - array, tuple and table elements (by allocation site);
  - core summaries (`map`, `apply`, `sort` comparators).

  Each call site gets a set of possible callees:
  - a single constant target becomes an attach-checked light call (§2.4);
  - a single `var` target becomes a guarded light call;
  - several targets become a switch on `def->native_code` plus a generic fallback.
- **Open-world boundary.** These are escaped:
  - values passed to unsummarised cfunctions, `eval`, `compile`, run-time `require`, environment tables, or across fiber/thread marshal;
  - exported top-level bindings.

  An escaped function's parameters are top at its XEP. IEP copies serve proven internal sites only.
- **Selective 1-CFA.** Applies to higher-order functions (a parameter flows to a callee slot) whose call sites pass different closure sets and whose body is at most 200 instructions. Capped at 8 contexts per function, ranked by loop depth and profile weight.

### 5.3 S2: shape inference

**Lattice.** An abstract value is a union of at most 4 shapes, or top:

- `number` (exact-int32 / int53 / double, with ranges later in S4);
- `nil`, `true`, `false`;
- small constant sets of keywords and strings;
- `array@S` and `tuple@S`: allocation sites, with length (exact / range / unknown) and element summaries (per-index tuples for fixed length at most 8);
- `table@S`: a closed key set or open;
- `record@T`;
- `closure@F`;
- `cfunction@C`;
- other pointer types.

**Heap abstraction.** One abstract object per allocation site, with **flow-insensitive** summaries (finding 12) and weak updates. An object that escapes goes to top. For binarytrees:

- leaf site `A1` has elements `{nil}`;
- node site `A2` has elements `{nil, A1, A2}`;
- `bottom-up-tree` returns `array@{A1,A2}`.

**Resizing.** Any resize op reaching a site clears "fixed length" for it. Escape does the same.

**Flow sensitivity.** Per basic block with joins. Branches refine values: `if x` removes nil and false; `nil?`, `number?`, `array?` and `=` narrow. Nil-unions are first-class.

**Interprocedural.** Parameter facts are the join over S1-resolved sites per context, and return facts the join of returns. A worklist with widening after 3 visits.

**Soundness rules (finding 12):**

1. Facts that depend on callers, or on heap summaries, are used without a guard **only inside IEPs**, which are called solely from proven sites. **They may remove only tag checks.** At the XEP they become guards.
2. **Bounds checks stay** unless the length fact is local (same function, the object created there, no intervening call or resize).
3. Facts derived from the function's own ops hold everywhere.

**Effect on the current refusals:**

- "return type not proven" and "param type not in the ABI set" only lower how far a copy is specialised;
- "slot mixes" becomes a tagged union slot;
- "branch condition is number not bool" becomes inline truthiness;
- "zero-arity thunk" stays in the VM.

**`infer.ben` facts are guarded contracts, not hard facts (finding 13).** Hint-seeded parameter types are enforced by wrapper checks, and profile seeds are unanimous observations. The Step 4 gate is therefore not "S2 is at least as precise as `infer.ben`". It is two checks:

- (a) every `infer.ben` fact that S2 contradicts is investigated, since one of the two is unsound or overly narrow;
- (b) S2's hard facts are validated by the forced-check differential (§7).

### 5.4 S3: polyvariant specialisation

- Contexts are the abstract parameter tuples per function. Each is projected onto a *codegen signature*: per-parameter representation plus the facts that change emitted code.
- Copies are ordered by profile weight, otherwise by loop depth and recursion.
- **No size budget cap** (owner decision). A soft limit of 8 copies per function prevents pathological growth and is reported in the build log.
- The generic copy always exists.
- A copy with a proven `number` return returns `double` (unboxed returns may live in C locals, finding 15).

### 5.5 What we take from Stalin and SBCL

- **Stalin (Siskind)** uses closed-world flow analysis, polyvariance by copying, representation selection, lightweight closure conversion, and a C backend.
  - *We take:* allocation-site heap abstraction; flow-driven representation selection; closure-flow results reused for S6; emitting C.
  - *We do not take:* the unguarded closed world (we keep the VM, XEP guards and attach checks) or unbounded analysis (a step ceiling with fallback).
- **SBCL** uses constraint-propagation type derivation, checks where types are not proven, per-variable representation (TNs), and full call versus local call with external entry points (XEPs).
  - *We take:* the XEP/IEP split; checks only where unproven; per-slot representation; propagation of derived return types; inline fast paths with out-of-line slow paths.
  - *We do not take:* declarations as the main precision source. Hints stay optional.

---

## 6. Staged plan

Each step merges separately after review and keeps the build working. Everything is automatic: no new user flags or environment variables.

**`BENDER_NATIVE_EXECUTORS` is a build-time define, not a run-time switch** (finding 4). The run-time escape hatches are the existing debugger and profiler refusals and the new `native_calls_ok` word (§2.4). For bisection, test builds compile the old paths with a define.

**Gates for every performance step: instruction counts plus milliseconds.**

- Instruction counts: `/usr/bin/time -l` "instructions retired" on macOS, `perf stat -e instructions` on Linux, over the suite programs. They are the primary metric on a loaded machine.
- Milliseconds: the quiet-panel protocol of `todos.md` (raw ms against Julia's best, rebuild after merge, slowdowns explained or rejected).
- Owner rule (Q10): merge if the step is net positive overall.

**File-size rules (AGENTS.md).**

- `tools/loop-executor.ben` (897 lines) and `tools/callgraph-tier-a.ben` (1371) do not grow; new lowering goes in new modules behind one-line hooks.
- No new subsystems in `src/core/vm.c` or `fiber.c`.

### 6.1 Step 1 (redesigned): light-frame direct calls for self and constant callees, tail-call lowering, depth cap

**Goal.** Run `bottom-up-tree`, `item-check`, `make-tree`, `cal-hash`, `check`, `get-hash` and the lru helpers natively, with calls that cost fewer instructions than the VM's. The review showed that admission onto the existing edge protocol costs more.

**Dropped from revision 1** (they already exist):
- native `put`/`puti` (`loop-executor.ben:650-690`);
- static continuation-edge selection (`callgraph-executors.ben:302-326`, default-on).

**Changes.**

1. **`lds` admission.**
   - Lower `lds D` to `s[D] = bender_wrap_function(bender_stack_frame(s)->func)`, the current function object.
   - Emitter: a new `tools/native-gen-self.ben` hooked from `loop-executor-plan.ben`.
   - Runtime: add `JOP_LOAD_SELF` to the registry allowlist in `native_registry.c:126-182`, a small local edit.
2. **Profile-free straight-line admission.** A new `tools/native-gen-select.ben` selects base-eligible functions without backward branches when they are self-recursive or reachable from a selected loop or recursive function. It never depends on profile counts.
3. **Inline light-frame direct call** (§2.4), generic tagged copy only:
   - for `lds` self-calls and constant fixed-arity callees with descriptors;
   - IEP per selected function;
   - `NfCtx`, `native_calls_ok`, attach-time identity for constants and per-call guards for `var` callees;
   - re-deriving `s` after calls, `cx->status` unwinding, and the hard depth cap;
   - the inline GC gate with in-place collection;
   - VM-parameterised helpers for the gate, collection and quantum trip.
4. **`tcall` lowering**:
   - to known native callees (frame replace plus C tail return, counted against the depth cap);
   - to the guarded `array/new-filled` constructor;
   - to inline container index reads;
   - everything else stays a boundary.
5. **Direct allocation.** `mkarr`/`mktup` of at most 4 items and guarded `array/new-filled 2` call the runtime constructors directly. Inline bump allocation comes with the GC track (§6.10).
6. **Shift contract.** Check whether `main`'s attach blocker (`shift_boundary_contract`, `binary-trees-native-refusal-analysis.md`) still applies at this base, and fix it only with a proven contract.

**Files.**

- New tools: `tools/native-gen-self.ben`, `native-gen-select.ben`, `native-gen-frame.ben` (call site, IEP prologue/epilogue, tcall), `native-gen-alloc.ben`, `native-gen-exit.ben` (call-site stubs; trivial without promotion). Each under 400 lines.
- New runtime files:
  - `src/include/bender-native-frame.h` (inline push/pop, `NfCtx`, `NF_EXIT`);
  - `src/core/native_frame.c` (stack-growth slow path, `native_calls_ok` maintenance, depth-cap unwind);
  - `src/core/native_vm_helpers.c` (VM-parameterised gate, collect, trip).
- Small edits: the registry allowlist, plus hooks where TRACE, BREAKPOINT, profiling and NV2 change so `native_calls_ok` is recomputed.
- Build lists: Makefile, `meson.build`, amalgamation, `BENDER_INSTALLED_TOOLS`.

**Tests and gates.**

- `make test`, `make test-executors`, and `make test-callgraph-golden` (intentional diffs reviewed and re-blessed with reasons).
- New tests:
  - `lds` closure identity;
  - recursion past `NF_DEPTH_MAX` (unwind and VM continuation);
  - overflow error text and trace equal to the VM's;
  - quantum-1 interrupts mid-recursion;
  - GC stress with in-place collection inside a chain;
  - a stack realloc during a chain (a deep frame with many slots forces growth);
  - tail-call traces ("(tail call)" markers);
  - TRACE, BREAKPOINT, profile and NV2 each toggled mid-run, so the light path steps aside;
  - `def` redefinition (the old constant keeps being called, as in the VM);
  - a `var`-rebound callee (the guard falls back);
  - a fiber yield and an `ev/sleep 0` in a callee;
  - a swap suspension through a boundary call;
  - an MSVC and Linux build of generated `native.c`, with the depth test at 100k.
- VM-versus-native differential over the suite.
- `native-skip`/`native-executor` census (D2).

**Measured core of this step [M].** See `native-general-tier-evidence/results.txt`; the machine was loaded, and the counts are three runs each. The probe hand-writes what the emitter would generate for `bottom-up-tree` and `item-check`:

| Arm | Instructions | Cycles | Output |
|---|---:|---:|---|
| VM (embedded host) | 27.44 G | 5.44–5.50 G | — |
| AOT native binary today (reference) | 27.95 G | 5.60 G | — |
| Light frames, tagged generic copy (Step 1 shape) | **16.03 G (−41.5%)** | 3.13–3.24 G (−42%) | identical |
| Light frames, typed copy (S3 shape) | 14.94 G (−45.5%) | 2.94–3.02 G (−45%) | identical |

The review's probe of revision 1's Step 1 measured 36–37 G against a 29–30 G baseline.

Probe limitations:

- Guard failures panic instead of exiting.
- A contested poll would panic instead of unwinding; all 147,204 trips were uncontested.
- The long-lived tree is still built by the VM in both arms.
- Unwind and exit-stub costs are cold and are not exercised.

**Expected effect [H, from the probe ratios].**

- binarytrees: instructions −35 to −42% on the whole program, and 1566 ms → 850–1000 ms on the quiet panel.
- merkletrees: the same mechanism, so a similar or slightly smaller gain. `cal-hash` mutates, so it needs barriers.
- lru: the helpers become native and tail calls stay native, but table work dominates, so instructions −10 to −25%. The ms estimate waits for measurement.
- sha256 and nbody: unchanged.

**Risks.**

- Frame-protocol correctness: the inline push must match `funcframe` for admitted shapes. Mitigations are a static assertion and a frame-dump differential.
- Every place that toggles TRACE, BREAKPOINT, profiling or NV2 must update `native_calls_ok`. A missed site means a debugger or profiler can miss a call. Mitigations: an audit by grep for every writer, plus a test per writer.
- Write-through omissions cause use-after-free. Write-through is therefore unconditional.
- Strong-tier review is required before merge.

**Stays in the VM or on the generic path:**

- vararg, named and struct-arg callees;
- `NEEDSENV` functions;
- nested defs;
- the module thunk;
- unknown callees (generic edge or exit);
- any call while `native_calls_ok` is zero.

### 6.2 Step 2: register promotion and exit stubs

- **Change.** Numbers and bools proven by *local* facts live in C locals. Tagged values are written through. Exit stubs are generated from §4.2. Unboxed values stay unboxed across light calls.
- **Files.** `tools/native-gen-exit.ben` (full stubs) and new `tools/native-gen-repr.ben`, which reuses Tier-A per-op lowering through `callgraph-tier-a-ops.ben`.
- **Tests.** A differential that forces an exit at every PC (test-build define), and the `native-exits.jdn` golden.
- **Expected [H].** Arithmetic-heavy bodies gain most. On binarytrees most of the probe's typed-copy gain (about 1 G of 16 G) needs S3 parameters and returns, not local promotion, so this step does little there. nbody and sha256 gain where executors box between ops.

### 6.3 Step 3: S1/S2 analysis, report-only

- **Files.** `tools/flow-cfg.ben`, `flow-lattice.ben`, `flow-core.ben`, `flow-solve.ben`, `flow-facts.ben`, `callgraph-flow.ben`.
- **Output.** `native-facts.jdn`; codegen is unchanged.
- **Gates (finding 13).**
  - Disagreements with `infer.ben`'s guarded facts are listed and adjudicated.
  - Unit tests on small programs: nil-union narrowing; the binarytrees and merkletrees node shapes; lru's `make-lru` key set (record whether it stays closed); escape to an unknown cfunction gives top; and a resize clears fixed length.
  - Analysis time is reported.

### 6.4 Step 4: codegen consumes facts

- **Change.** Inside IEPs, drop tag checks proven by interprocedural facts. Keep bounds checks unless local. Use raw pointer locals for proven arrays and records, one-compare nil-union truthiness, the closed-key-set table cache, and record field offset loads (C#2 step 9). Add the number-key table probe inline.
- **Files.** New `tools/native-gen-facts.ben` and `native-gen-table.ben`.
- **Gate.** A forced-check differential: a test-build define re-enables every removed check. Every unguarded fact must come from a unit-tested rule.
- **Expected [H].** Tree rows gain a few percent (tag checks are cheap). lru gains from table caching. Measure first.

### 6.5 Step 5: B2 completion and Tier-A folding

- **Change.** Tier-A loop kernels become unboxed light-frame bodies, and the `%boxed` wrapper and name-rebinding route is retired (owner decision). This removes the "loop requires resumable VM quantum polls", "slot mixes" and "number not bool" refusals.
- **Files.** New `tools/native-gen-loop.ben`; small edits in `callgraph-native-lib.ben` and `tools/mkimage.ben` (the rebinding removal).
- **Tests.** `(type f)` is `:function` for every natively compiled function. Existing native-lib goldens are re-blessed with reasons.

### 6.6 Step 6: B3 with PGO

- **Change.** Soft facts, guards and exits; per-VM copy state and the storm rule; the profile format bump.
- **Files.** New `src/core/native_deopt.c`, `tools/native-gen-spec.ben`; profile additions in `callgraph-profile.ben`, plus a new runtime profiler module beside `vm_site_profile.c`.
- **Tests.** Profile-violating inputs (the guard fires and the copy is disabled), and mixed-type differentials.

### 6.7 Step 7: S3 polyvariant copies

- **Change.** Contexts, codegen signatures, XEP copy selection, typed IEP returns.
- **Files.** New `tools/flow-spec.ben` and `native-gen-copies.ben`.
- **Expected [M-anchored H].** The probe's typed copy is 1.1 G (about 7%) below the tagged one on binarytrees, so roughly another 7% of instructions on tree rows. Library-heavy code gains from specialised `map`/`reduce`.

### 6.8 Step 8: selective 1-CFA and native inlining

- **Files.** New `tools/flow-kcfa.ben` and `native-gen-inline.ben`. Reuse `native-inline-tree.ben` where it fits.

### 6.9 Step 9 (optional): lazy frames for non-failing leaves

This generalises Candidate B. Pursue it only if profiles after Step 7 still show frame push and pop as a top cost.

### 6.10 Interface needed from the GC track (owner: nursery pages plus bump allocation first)

The native tier needs these from the separate GC design:

1. **An inline bump fast path callable from generated C.** A static-inline function in an exported header (`bender-native-alloc.h`) that takes `(BenderVM*, BenderFiber*, memtype, size class)` and returns an initialised object header or NULL (slow path). Requirements:
   - no TLS;
   - no collection;
   - pressure accounting identical to `bender_gcalloc_inline_charge`;
   - the header layout versioned and checked at `native_init` (fail closed).
   - Ideally the per-fiber heap-list link is gone (nursery pages make the bump pointer the only cursor), so the fast path is about 3–4 instructions plus header stores.
2. **A minor-collection safepoint API.** `vm_gc_due_at(vm, f)` (inline) and `bender_native_collect_vm(vm, f)`. The collector must accept being called with native light frames on the fiber: real frames, slots written through, C locals holding only unboxed values or raw heap pointers whose tagged values are in slots.
   - If nursery collection ever *moves* objects, raw heap pointers in C locals become invalid. The native tier would then have to reload them from slots after every safepoint. **Ask the GC design to state whether nursery objects can move.** Reloading is cheap for the emitter, but it must be known.
3. **The barrier contract** for stores into nursery versus old objects, including whether "no safepoint since birth" still licenses skipping the barrier.
4. **Stack-move notification.** If a minor collection shrinks fiber stacks, native code already re-derives `s` after every safepoint (§2.5). The GC design must not hand out stable pointers into the value stack.

---

## 7. Verification strategy

- **Differential harness** (`test/native-differential/`): every suite program and executor test in VM and native mode, comparing stdout, exit code and error text with the full trace. Plus forced-exit and forced-check modes (test-build defines).
- **GC:** `BENDER_GC_VERIFY` builds, asan-arena, stress collection at every safepoint, and forced stack growth and shrink during chains.
- **Interrupts and fibers:** quantum 1; the time slice; yield, `ev` waits and swap suspension in callees.
- **Goldens:** intentional changes re-blessed with reasons; `native-facts.jdn` and `native-exits.jdn` goldens for small fixtures.
- **Cross-platform CI:** Linux x86-64 GCC, Linux arm64 (pointer shift 2), Windows x64 MSVC, macOS arm64 Clang.
- **Measurement:** instruction counts plus quiet-panel ms after each step, with the D2 census and profile.

## 8. Cross-platform and "automatic" constraints

- **Generated C:** C99 plus guarded extensions with MSVC fallbacks; no computed goto. FP pragmas for GCC and Clang, plus MSVC `float_control(precise, on)` and `fp_contract(off)`.
- **Calling conventions:** no 16-byte struct returns and no `musttail`; register returns on SysV, AAPCS64 and Win64.
- **Stack depth:** a hard native depth cap, not stack-bounds inference (finding 9), with an MSVC test.
- **TLS:** read once per entry. Helpers take the VM (finding 10).
- **Exported inline headers** carry a layout version that `native_init` checks (fail closed).
- **Automatic:**
  - no new user flags or environment variables;
  - `BENDER_NATIVE_EXECUTORS` stays a build-time define;
  - the many existing per-feature environment switches in `loop-executor.ben` and `callgraph-executors.ben` are follow-up removal candidates once each is subsumed.

## 9. Owner decisions and remaining questions

**Decided by the owner (relayed by the coordinator):**

- **Build time and binary size do not matter** (parallelise builds; trim later). There is no budget cap; old Q1 is dropped.
- **Keep the redefinition check.** Implemented as an attach-time check for `def` constants plus per-call guards for `var`/`varfn`/`:redef`, so semantics are unchanged (finding 11).
- **Native functions stay ordinary functions** (`(type f)` is `:function`); the `%boxed` route is retired (Step 5).
- **GC:** nursery pages plus bump allocation come first, alongside these steps, in a separate design (interface in §6.10).
- **Answers given by standing rules:**
  - Q2: yes (introspection differences only during native execution);
  - Q3: disable per process, with per-VM state;
  - Q6: profile bump approved;
  - Q8: superseded by the redesigned Step 1;
  - Q9: approved (no general tier under `NO_NANBOX`);
  - Q10: merge if net positive overall.

**Remaining questions:**

1. **Q11. `NF_DEPTH_MAX`.** A fixed native depth cap (proposed 512) bounds C-stack use on all platforms, but deep recursion beyond it runs in the VM. Should the cap be per-platform (for example larger on 8 MiB main-thread stacks), or one constant everywhere for predictability? Recommendation: one constant, raised only with a measured per-platform minimum stack size.
2. **Q12. Moving nursery.** If the GC design allows nursery objects to move, the native tier must reload raw heap pointers after every safepoint (a small cost). Should the GC design be allowed to choose a moving nursery, given that cost? This also affects C extensions.
3. **Q13. `var`-bound hot callees.** Programs that call through `var`/`varfn` (for example REPL-style code) pay a per-call guard of about 3 loads. Is that acceptable, or should a `var` that is never `set` in the analysed program be treated like a constant, with an attach-time check plus a write barrier on the ref cell that invalidates native copies?

## 10. Uncertainties stated plainly

- The probe hand-writes the generated code for two functions. The real emitter may produce slower code, for example more slot traffic, and unwinding and exit costs are not exercised. Step 1's gate is the emitter's instruction count, not the probe's.
- Whole-program percentages assume the long-lived tree and `main` behave as in the probe.
- lru's gain depends on table costs that this tier does not remove.
- GC and allocation (about 45% of the probe's remaining samples) bound the tree rows until the GC track lands.

## 11. Review findings: disposition

| # | Finding | Disposition |
|---|---|---|
| 1 | Edge-protocol admission costs about 250 instructions more per call; Step 1 regressed 20–35% | **Accepted.** Step 1 is redesigned around inline light frames (§6.1). The probe measured −41.5% instructions (tagged form) against the VM. The "6 ns/call" figure is withdrawn. |
| 2 | `tcall` is unhandled and on hot paths | **Accepted.** Tail-call lowering is part of Step 1 (§2.4), to native callees, guarded constructors and container index reads. |
| 3 | Native put/puti and static continuation edges already exist | **Accepted.** Removed from Step 1; listed as reused (§1.3). |
| 4 | `BENDER_NATIVE_EXECUTORS=0` is build-time only | **Accepted.** Corrected in §6 and §8. Run-time stepping aside is via `native_calls_ok`. |
| 5 | The value stack moves; re-derive `s` | **Accepted.** Rule in §2.4/§2.5, applied in exit stubs (§4.2) and in the probe. |
| 6 | The light-frame guard must cover TRACE, profile, BREAKPOINT and the continuation switch | **Accepted, as a per-VM `native_calls_ok` word** (§2.4) maintained by every writer of those states, with a test per writer. |
| 7 | Native activation v2 not addressed | **Accepted.** Light frames build on it: when `NV2_FRAME_ENABLED()`, `native_calls_ok` is zero and the generic path (which goes through `NV2_FRAME_ENTER`) is used (§2.4, §2.8). |
| 8 | Swap-suspend resumes native C frames in place | **Accepted.** Boundary calls re-derive the stack, the GC state and `native_calls_ok` afterwards, and unwind if the frame no longer matches (§2.7). |
| 9 | C-stack limits undefined for Windows malloc'd stacks, lanes and host threads | **Accepted.** A hard depth cap replaces headroom inference, with an MSVC 100k test (§2.4, Q11). |
| 10 | TLS lookups in helpers | **Accepted.** VM-parameterised helper variants in `native_vm_helpers.c` (§2.2). |
| 11 | `def` callees are constants; check at attach time, guard only `var`/`:redef` | **Accepted** (§2.4). This matches the owner's "keep the redefinition check". |
| 12 | Interprocedural facts may remove only tag checks, only in IEPs; keep bounds; heap summaries flow-insensitive | **Accepted** (§4.3, §5.3, §2.6). Revision 1's "drop bounds checks for proven fixed lengths" is withdrawn except for local facts. |
| 13 | `infer.ben` facts are guarded, not hard; fix the Step 4 gate | **Accepted.** The gate is replaced by disagreement adjudication plus the forced-check differential (§5.3, §6.3). |
| 14 | Don't bump the epoch per collection; constant callees shouldn't depend on it | **Accepted** (§2.4, §2.5). The existing executors keep their own epoch use. |
| 15 | Storm bit in per-VM or atomic storage; only unboxed returns in C locals; no per-call telemetry in IEPs | **Accepted** (§4.3, §2.1, §2.2). |

## 12. Step 1 implementation notes (agent-implemented)

Deviations from section 6.1, with reasons:

1. **Constant callees use a per-call descriptor guard, not an attach-time check.** In AOT images module-level callees are loaded through upvalues (`ldu`), not constants, and descriptor attach is lazy and cyclic for mutual calls. The guard (`def->native_code == &descriptor`, about 8 instructions) is sound in every attach order. Self calls through `lds` have no guard.
2. **No GC check after a light call returns.** Every allocating op in a light body is followed by its own `nf_gate`, so nothing can be newly due on return. Allocation accounting is the VM's; collection timing may differ (section 2.3).
3. **`lds` is lowered only by the light tier.** The old executor eligibility (`loop-executor-plan.ben`) is unchanged; loop functions with `lds` (merkletrees `check`) are served by the light tier, which supports backward jumps with the VM's poll.
4. **Selection** excludes any function with a call it cannot close (unknown cfunctions, higher-order calls); such functions stay in the VM or the old tiers.
5. **Quantum budget 1** cannot run a whole program (the VM re-trips its re-executed poll forever), so the suite uses budgets 2 and 3.
6. `native_calls_ok` is also refreshed at every native entry (covers NV2 and the cross-thread attach count); writers hooked: trace/untrace, profile start/stop, breakpoint writes (sticky). The shift-contract blocker of `binary-trees-native-refusal-analysis.md` no longer applies at this base: `loop-executor.ben` already emits contract 2 for shift words.
7. Closure callees (upvalues) are admitted for light descriptors in `native_call_enter` (each `ldu` re-validates its env).
