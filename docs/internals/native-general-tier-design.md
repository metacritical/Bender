# General native tier: tagged-value ABI, resumable native loops, speculation, and whole-program shape analysis

**AI-authored design document (agent-generated, 2026-12-13).** Nothing here is implemented yet. The project owner set the goal: Bender should be as fast as Julia and approach C/Rust on the extended (Benchmarks Game style) suite, while staying a safe dynamic language with an embedded VM. The owner also set the to-do items this document covers: B1, B2, B3 and S1–S3 of `todos.md`, plus the order "design doc, then strong-model review, then implementation". The design, the probes and every estimate are agent work. Hypotheses are labelled **[H]**. Facts checked in the code are given with file references. Measurements are labelled **[M]** and say where they came from.

Base: master `94732d1e2` (worktree `/private/tmp/bender-ngen`, branch `design/native-general`). The source tree is the same as `c1c493ca2`, where the panel was measured; the commit in between only adds `todos.md`.

---

## 0. Summary

Bender already has the two halves of a general native tier. It does not have the piece that joins them.

- **Tier-B frame executors** (`tools/loop-executor*.ben`, the `nx_N` functions in generated `native.c`) run over boxed VM frame slots (`s = f->data + f->frame`). They can be entered at any bytecode PC whose bit is set in the region mask. They leave with `NX_EXIT(pc, BENDER_NATIVE_VM|INTERRUPT)`, which is the same thing as a deopt. They already have inline fast paths for array index, buffer index and keyword table reads with a hash-slot cache, and direct native-to-native **framed** calls (`native_call_edge.c`). Because their state is always the VM frame, they need no deopt metadata, poll correctly, and give identical errors and traces. Three things keep them from covering whole programs:
  - admission: no `lds`; straight-line functions need PGO call counts; every `mk*` op and `put` is a boundary exit;
  - each call goes through the generic `bender_native_call_enter` plus `bender_fiber_funcframe` protocol, roughly 6 ns per call [M, `native-recursive-executor-design.md` §1];
  - every value is reloaded from and stored to `s[]`, so clang cannot keep anything in registers across a helper call.
- **Tier-A typed kernels** (`tools/callgraph-tier-a*.ben`, `callgraph-native-lib.ben`) are frameless C functions with unboxed locals. They produce near-C code, but they cannot be preempted, so loops are refused. They refuse every type outside a numeric/pointer ABI set. Their deopt works by undo plus replay from the function entry, which only works for loop-free code.

**The design in one paragraph.** Tier-B is promoted to *the* native tier for all functions, and three things are added to it. (1) A **light-frame calling convention**: known callees get a direct C call with an inline frame push, return in a register, and unwind by plain C returns. (2) **Register promotion with exit stubs**: tagged values are written through to frame slots, unboxed values live in C locals, and every exit or guard has a generated stub that boxes the locals back into the frame. That stub is the deopt metadata. (3) **Static shape facts** from a new whole-program flow analysis (S1/S2) and specialised copies per argument shape (S3). Together these remove tag checks, keep numbers unboxed, and give typed internal entry points. The same exit stubs make loops resumable (B2) and make speculation on profiled types safe (B3). Tier-A's typed kernels become the "fully specialised copy" case of the same tier, not a separate ABI.

**What this can and cannot do for the panel** [H]. On binarytrees and merkletrees roughly 65% of native-binary time is `run_vm` plus `bender_fiber_funcframe`; GC and allocation take about 25–30%. B1–B3 and S1–S3 attack the first part. Even a perfect result there leaves allocation and GC at about 400 ms on binarytrees, against Julia's 227 ms best. **Julia parity on the allocation rows also needs the GC/allocation track** (C#13 top-pointer caching, minor-time reclamation or nursery page reset, records). This document names those dependencies but does not design them.

---

## 1. Starting evidence

### 1.1 Panel and profile (supplied with the brief; measured 2026-12-13 on `c1c493ca2`, quiet machine)

| Program (panel input) | Julia best ms | C ms | Bender native ms | Native-binary profile |
|---|---:|---:|---:|---|
| binarytrees (16) | 227 | 244 | 1566 | ~65% `run_vm` + `bender_fiber_funcframe`, ~25–30% GC/alloc |
| merkletrees (16) | 382 | 326 | 1773 | ~65% `run_vm`, ~25–30% GC/alloc |
| lru (1000 10000000) | 832 | 338 | 5710 | ~30% `run_vm`, ~25% `bender_dict_find`/`bender_hash`, rest GC/alloc |
| sha256 (400) | 619 | 197 | 1314 | ~95% native code already |
| nbody (8000000) | 736 | 328 | 1246 | — |

### 1.2 Refusals reproduced on this worktree (agent probe, 2026-12-13)

These come from `bender --aot <prog> --no-auto-pgo --native` on the worktree build:

```
binarytrees: native-skip 1 bottom-up-tree return type not proven: ?: params [long] ret ?
             native-skip 2 item-check param type not in the ABI set: unknown: params [?] ret long
             native-skip 3 main loop requires resumable VM quantum polls
             native-executor 3 main
             native-helper-skip 3 16 bottom-up-tree callee=1 body not translatable   (x6 sites)
merkletrees: native-skip 2 cal-hash param type not in the ABI set: any
             native-skip 1 make-tree slot s3 mixes nil/long/array
             native-skip 3 get-hash branch condition is number not bool
             native-skip 4 check / 5 main loop requires resumable VM quantum polls
lru:         native-skip 2..6 make-lru/unlink/push-back/lru-get/lru-put param type not in the ABI set: unknown
             native-skip 7 main loop requires resumable VM quantum polls
all:         native-skip 0 thunk zero-arity: no ABI inputs
```

All the `native-skip` lines are **Tier-A** refusals (`callgraph-native-lib.ben:89-139`, `callgraph-tier-a.ben:417-419,659-663`). Tier-B does admit `main` in all three programs. With `BENDER_EXECUTOR_LEAF_MIN_CALLS=0 BENDER_EXEC_DEBUG=1`, `bottom-up-tree` and `item-check` are still `eligible=false`. The cause is `lds` (`JOP_LOAD_SELF`), which is in neither the emitter allowlist (`tools/loop-executor-plan.ben:31-47`) nor the runtime registry switch (`native_registry.c:126-182`). The C run therefore looks like this: the `main` executor reaches a call, exits to the VM, and the VM interprets the whole tree recursion.

The `thunk` is the module's top-level thunk. It runs once, so it is irrelevant here and stays in the VM.

### 1.3 Existing machinery this design reuses (not redesigned)

| Piece | Where | Reused as |
|---|---|---|
| Frame executors, per-PC entry, `NX_EXIT` | `tools/loop-executor*.ben`, `vm_native_attach.h`, `vm.c:597-652` | The body emitter and the VM↔native entry protocol |
| Direct framed native calls | `native_call_edge.c:104-168`, `bender_native_call_enter` (`vm.c:474-568`) | The semantic model for light frames (§2.4); the generic fallback edge |
| Bytecode-word verification and epochs | `bender_native_revalidate`, `native_registry*.c` | The safety check that native code matches the funcdef it attaches to |
| Strip cold exits | `native-loop-strip.ben:176-195` (`emit-exit`, `emit-exit-before`) | The template for exit stubs: publish written slots, resume at the original PC |
| Lazy virtual frames and per-site materializers | `native_fib_rec.c`, `native_rec_runtime.h`, `native-recursive-executor-design.md` §3 | Evidence that native recursion with exact polls reaches about 42 instructions per call, against 16.4 for Julia; the materializer pattern |
| Tier-A per-op lowering and FP strictness | `callgraph-tier-a*.ben`, the generated `native.c` prologue | Unboxed arithmetic and comparison lowering, strict-FP pragmas |
| Inline keyword field read with slot hint | `loop-executor.ben` S3-lite (`nxfh_` cache) | The table inline cache |
| Record native probes | `tools/loop-executor-record.ben`, `record_fast.h` | Record field access when the type is not proven |
| PGO rows: param masks, `:elems`, receivers, key sets, ranges | `callgraph-profile.ben:67-208` | Soft facts for speculation (§4.3) |
| Inline allocation | `gc_alloc_fast.h` (`bender_gcalloc_inline_charge`) | Native allocation (§2.6) |
| Inline barrier wrapper | `gc_fast.h:28` (`bender_gc_barrier_value`) | Native stores |

---

## 2. B1: the tagged-value native ABI

### 2.1 Value representation

Generated code uses the runtime's `Bender` type unchanged. There is no new encoding.

- On x86-64, arm64 (Linux and Windows) and riscv64, `BENDER_NANBOX_64` is the default (`bender.h:341-363`). A `Bender` is a 64-bit union. Doubles are themselves. Other types use the tag `(type | 0x1FFF0) << 47` with a 47-bit payload. On non-Apple arm64, `BENDER_NANBOX_64_POINTER_SHIFT=2` shifts pointers. The generated prologue already inlines `nx_nanbox_to_pointer` and the related helpers with that shift.
- `BENDER_NANBOX_32` (32-bit) is also 8 bytes, and the tier supports it the same way.
- `BENDER_NO_NANBOX`, a 16-byte struct, is a debugging configuration. **The general tier is disabled under it.** The existing executors keep working as they do today. This is open question Q9.
- Unboxed C representations inside native code: `double` for numbers; `int32_t`/`int64_t` only under Tier-A's existing exact-integer guards; `bool` for proven booleans; raw `BenderArray*`/`BenderTable*`/payload pointers for proven pointer types. Raw pointers are only valid while the tagged value is also held in a frame slot (§2.5).
- Records are `BENDER_ABSTRACT` values (`records-design.md` §1). The record test is the header discriminator plus the type id; it never reads `bender_abstract_head` on an unproven value.

### 2.2 Three entry points per native function

The pattern comes from SBCL's external and internal entry points (§5.4). Each native function body `F` is emitted as:

1. **VM entry (XEP), unchanged executor signature.** `BenderNativeStep nx_F(BenderFiber *f, BenderFuncDef *d, uint32_t **pc)`. The VM, the trampoline and edge calls use it. It can be entered at any PC in the region mask. Behaviour stays exactly as today: if the PC is 0 and the argument tags match a specialised copy's entry guard, it calls that copy's internal entry; otherwise it runs the generic body.
2. **Internal entry (IEP)**, one per specialised copy (§4.6): `RET nf_F_k(NfCtx *cx, A0 a0, ..., An an)`. `RET` and the `Ai` are `Bender` or unboxed C types. Only native code calls it, from call sites where the callee's identity and the argument shapes are proven or guarded. It assumes the caller has already pushed its light frame (§2.4).
3. **Resume entries.** These are the existing per-PC labels of the generic body, reached through the XEP switch. The VM uses them after a native chain has unwound (§2.4, step 6).

`NfCtx` is a small struct on the native entry's C stack:

```c
typedef struct NfCtx {
    BenderFiber *f;         /* current fiber (stable across a native chain) */
    BenderVM *vm;           /* &bender_vm, read from TLS once per XEP entry */
    BenderNativePollCache *poll; /* existing cached poll view */
    uint32_t status;        /* 0 = running; NF_UNWIND_VM / NF_UNWIND_INTERRUPT */
    uint32_t depth;         /* native C nesting depth in this chain */
    const char *stack_limit;/* C-stack headroom limit for this fiber */
} NfCtx;
```

Reading TLS once per entry matters on Darwin, where `_tlv_get_addr` took 78 self samples in the binary-trees profile (`binary-trees-gap-design.md` §2.2).

### 2.3 What stays identical to the interpreter (the identity contract)

These must stay identical, and differential tests enforce it (§7):

- Program output, return values and error values.
- **Error messages and stack traces**: function names, PCs and source lines, and the "(tail call)" markers.
- Signal and yield semantics, including `ev` suspensions and fiber resume values.
- Poll placement and count: one poll per call edge and per taken backward jump, exactly where the VM polls. Interrupts resume at the same PC.
- Strict IEEE binary64 results (the existing `fp-contract=off` and quiet-compare rules).

These may differ, as they already do between the VM and the existing executors: GC timing, and therefore when weak tables are cleared and finalizers run; performance counters; and `debug/stack` slot contents observed *during* native execution. A debugger disables native code entirely (`BENDER_FIBER_BREAKPOINT` refusal), so the last item can only be observed through profiling hooks, which also disable native entry.

### 2.4 Calling convention: light frames

A light frame is a real VM frame (`BenderStackFrame` header plus `slotcount` slots on `f->data`). The difference from `bender_fiber_funcframe` is that it is pushed by inline generated code, using facts proven at compile time. Because it is a real frame, the GC, stack traces, `debug/stack` after an unwind, the VM resume path and overflow checks all work unchanged.

The steps at a native call site `call dst callee` in function `F`, when the callee `G` is known or guarded:

1. **Identity guard.** The callee value in its slot must be the expected function. For `lds` self-calls this is free: the frame's own `func`. For constant or `def` callees the check is `bender_checktype(v, FUNCTION) && unwrap(v)->def->native_code == &nx_G_desc`, and then the epoch check `def->native_verified_epoch == cx->vm->native_epoch`. On mismatch, use the generic edge (`bender_native_edge_call`) or exit at the call PC.
2. **Poll.** Use the cached poll, exactly as `JOP_CALL` does. If it trips, exit at the call PC with `INTERRUPT`; nothing has been mutated yet.
3. **Depth and capacity.** Check `f->stack_overflowed`, `f->stacktop > f->maxstack` (VM-owned errors: exit and let the VM raise them), `f->stacktop + FRAME + slotcount(G) <= f->capacity` (otherwise a slow path grows the stack and recomputes `s`), and C-stack headroom (`(char*)&local > cx->stack_limit`, otherwise unwind; see below).
4. **Commit and spill.** Store the caller's PC into its frame header (one store), and write every live tagged value that is not already in its slot (§2.5).
5. **Push.** Inline: write the header (`prevframe`, `func`, `pc = G.bytecode`, `flags`), write the arguments into `G`'s first slots, nil-fill the remaining `slotcount(G) - argc` slots (a small constant count), and set `f->frame` and `f->stacktop`. This is everything `funcframe` does for a fixed-arity, no-env, no-vararg callee. Those properties are checked at compile time from the funcdef flags, and the bytecode-word verification re-checks them at attach time.
6. **Call** `r = nf_G_k(cx, args...)`. Then test `cx->status`. If it is nonzero, the callee chain has unwound (below), so go to this site's exit stub. That stub boxes the unboxed locals into `F`'s slots, leaves `F`'s PC at the call PC, and returns with the same status.
7. **Return** (in `G`): pop the frame inline (`f->frame = prevframe; f->stacktop = ...`), then return `r` in a register. The caller stores `r` into `dst` (or keeps it in a C local), then performs the VM's post-return GC gate (§2.5).

**Unwinding.** Unwinding is the only way control leaves a native chain other than a normal return. It happens when an exit is taken anywhere: a failed guard, a VM-owned error, an unsupported op, a tripped poll, too much C-stack depth, or a boundary call that must hand over to the VM (§2.7). The innermost function's exit stub writes its live state into its own frame and sets its PC to the exit PC. That frame is now the top VM frame. The stub then sets `cx->status` and returns. Each caller sees the status after its call and runs its own call-site exit stub. The XEP finally returns `BENDER_NATIVE_VM` or `INTERRUPT` with `*pc` set to the innermost exit PC. The VM resumes the innermost frame. When that frame returns, the ordinary `JOP_RETURN` delivers the value to the caller frame at call PC + 1, and `vm_native_reenter` (`vm_native_attach.h:117`) re-enters the caller's executor at that PC if its mask bit is set.

This is exactly the existing edge-call model (`native_call_edge.c` header comment: "interrupts unwind by plain C returns: no executor ever yields from C, so no C frame is pinned across a fiber switch"). The new part is that the fast path no longer goes through the generic call-enter and ret-pop protocol.

**Status channel.** `cx->status` costs one L1 load per call and works for unboxed `double` returns. A sentinel encoding in the `Bender` return (for example a nil-tagged payload 0, which `bender_wrap_nil` never produces) would save that load. It is a later micro-optimisation, to be measured, and is not part of the ABI.

**MSVC note.** Do not return 16-byte structs: MSVC x64 returns them through a hidden pointer. `Bender` and `double` returns plus the status field avoid this on every target.

**C-stack depth.** Fibers with native stacks run on their own 2 MiB C stacks (`native-fibers.md` Phase 1); other code runs on the thread's stack. Before implementing, check which of these is the default for ordinary fibers. `cx->stack_limit` is computed at XEP entry from the current fiber's C-stack bounds, with a reserve of at least 64 KiB. Exceeding it unwinds, and the VM continues the recursion in `run_vm`, which does not recurse in C. New native chains then start from `run_vm`'s C frame, so C-stack use stays bounded. Today's edge cap of 16 C frames (`BENDER_NATIVE_EDGE_DEPTH`) is replaced by this headroom test. The binarytrees recursion depth is 17 at the panel input, so it would already reach the cap. The address comparison is portable (GCC, Clang and MSVC) and needs no `__builtin_frame_address`.

**Tail calls.** Self tail calls are already loops (`compile_selftail.c`). A tail call to another known native callee replaces the frame inline (pop then push) and returns the callee's IEP result. This is a C call in tail position. C compilers usually turn it into a jump, but the design does not rely on that, because `musttail` is Clang-only. A chain of tail calls between different functions, such as a mutual-recursion state machine, could grow the C stack. The headroom test catches that and unwinds to the VM, whose `JOP_TAILCALL` is constant-space. The frame's tail-call flag is set exactly as `JOP_TAILCALL` sets it, so traces match.

**Calls that stay on the generic path.** These include vararg, struct-arg and named-arg callees; callees whose closure needs `NEEDSENV`; trace or profile mode; and unknown callees. They use today's `bender_native_edge_call`, or exit at the call PC.

### 2.5 GC interaction

Facts from the code (GC map):

- The collector is **non-moving** mark-sweep with page-granular generations. Raw pointers stay valid as long as the object is reachable.
- **The C stack is never scanned.** Roots are fiber stacks, `bender_gcroot`, shadow roots and the remembered set.
- **`bender_gcalloc` never collects** (`gc_barrier.c`). Collection happens only at explicit safepoints: `maybe_collect`, `bender_collect`, `bender_native_maybe_collect`, and anything that re-enters the VM.

Native-tier rules that follow from these facts:

1. **Write-through for tagged values.** Every slot that holds a tagged (non-unboxed) value is stored to `s[slot]` when it is defined. The C local copy is used for reads. This costs one store per definition. It needs no liveness analysis and no spill code before calls, and it keeps every heap reference visible to the collector at every safepoint. Callers cannot have their slots modified by callees: `NEEDSENV` functions, whose slots closures can see, keep today's executor lowering without promotion. A later optimisation can drop the store for values that are provably dead before the next safepoint.
2. **Unboxed values live only in C locals.** They are not GC-relevant. They are written to slots only by exit stubs (§2.4, §4.2).
3. **Raw pointers need a rooted tagged copy.** A raw `BenderArray*` local is legal only while some frame slot holds the tagged value. Rule 1 provides that, because the tagged value was written through when the slot was defined. The analysis treats the raw pointer and the slot as one value, and its live range is the slot's.
4. **Safepoints in native code.** The VM checks `maybe_collect` after calls, returns and certain allocating ops. Native code places an inline `gc_due` test (the three counter comparisons of `vm_gc_due_at`) at the same kinds of points: after each call returns and after allocation sites. When it is due, native code calls `bender_native_collect_here(cx)` **in place**. Every live reference is already in some light frame's slots, so no unwinding is needed. Because the collector does not move objects, C locals stay valid afterwards. After an in-place collection the epoch moves (as `bender_native_alias_after_call` does today), so the next internal call revalidates its callee once.
5. **Barriers.** Every store of a heap value into an existing array, table or record uses `bender_gc_barrier_value`. It is inline for immediates and calls `bender_gc_barrier` for heap values. Stores into an object allocated in the same native region with no safepoint since its birth skip the barrier, matching birth stores in `bender_array_n`. The emitter proves "no safepoint since birth" locally. The default is to emit the barrier.
6. **Allocation pressure accounting is identical to the VM's.** Native allocation calls the same constructors or the same inline path with the same charge.

### 2.6 Inline fast paths

Each fast path has a guard. If the guard fails, control falls to an exit stub (exit before the PC), so the VM performs the op and raises any error itself.

| Operation | Fast path | Without facts | With S2 facts |
|---|---|---|---|
| Array/tuple index `(a i)`, `get`, `in` | tag check, int check, `(uint32_t)i < count`, `data[i]` | as today in executors | drop the tag check; drop the bounds check when the length is fixed and proven (tuples always; arrays only when S8-lite proves no resize) |
| Array store `put`/`puti` | tag, int, bounds, store, barrier | today: a boundary exit | as left, minus proven checks |
| Record field `(n :f)` | discriminator, id compare, offset load | `bender_record_native_get` probe | a plain offset load for proven record types; numeric fields stay unboxed |
| Table get, keyword key | hash-slot hint cache (`nxfh_`), slow `bender_native_table_field_slow` | as today (S3-lite) | when S2 proves a closed key set: a per-site cache of `(table capacity, slot index)` checked by key identity |
| Table get, number key | inline `bender_hash` of the number plus one probe; slow path to `bender_table_get` | new (B4 territory; lru's 25%) | — |
| Allocation `@[a b]`, `[a b]`, `array/new-filled 2 x` | `bender_gcalloc_inline_charge` (static inline from `gc_alloc_fast.h`, exported to generated code via `bender-native-alloc.h`), inline-array header init, birth stores | today: a boundary exit or a VM call | the same; `array/new-filled` is guarded by cfunction pointer identity with argc 2 and an int count |
| Truthiness `(if x ...)` | `bender_truthy` inline: `x != nil && x != false` | today: "branch condition is number not bool" in Tier-A | a single compare when S2 proves `T|nil` |
| Arithmetic | number tag check, unboxed op | as today | no check when proven number |
| `=` identity | bit compare (existing `NX_SAME_BITS`) | as today | — |

The inline allocation path is not a bare pointer bump. Each object is linked into the fiber's heap list, so the inline path makes about ten stores (GC map §3). A true bump-only path needs the nursery page design (C#13, `BENDER_NURSERY_PAGES`, currently off) and is outside this document.

### 2.7 What calls into the runtime

- Slow paths: allocation (`bender_gcalloc_slow*`), the barrier for heap values, table probe misses and resizes, stack growth, and `bender_native_collect_here`.
- **Boundary calls** to arbitrary cfunctions. These use the VM's C-function protocol: commit the PC, write back *all* unboxed locals (a full materialization of this frame), `bender_fiber_cframe`, the call, `popframe`, then the GC gate.
  - Full write-back makes the frame VM-exact before the call. So if the cfunction panics (longjmp past the native C frames) or suspends (`bender_await` or a signal), the fiber's frames are a correct VM state. On resume the VM continues interpreting at call PC + 1, and executors re-enter there.
  - **Yield across native frames is therefore "resume in the VM".** There is no CPS and no stackful native continuation. The cost is paid only when a yield happens.
  - The existing leaf cfunction list (`native_leaf_call.c`) stays as the "known pure, non-yielding" set, which can skip the full write-back.
- Panics. `bender_signalv` longjmps through native C frames. Native frames must hold no non-GC resources across calls. This is the existing executor rule (`vm.c:587-593`). Any new per-chain counter, such as `native_edge_depth`, is reset through the activation unwind hook that `bender_signalv` already calls.

### 2.8 Fibers, `ev`, threads

- One VM per thread, with TLS `bender_vm`. `NfCtx.vm` caches it once per entry.
- A native chain never switches fibers itself. `resume`, `ev/*`, channel ops and `yield` are boundary calls (§2.7) or VM-owned ops: exit before the PC.
- Native code never calls `bender_fiber_yield`; the C-stack swap path stays for C extensions.
- Strict or isolated procs: the barrier already enforces the export rule and may panic. That is acceptable, because the frame is committed before the barrier call. The emitter therefore treats a heap store into a container that may be shared as a *panicking* runtime call (commit the PC and write back first).

---

## 3. B2: native loops with resumable polls

**Problem.** Tier-A refuses loops (`callgraph-native-lib.ben:129-139`, "A C loop cannot yield a VM quantum and later resume its native stack/locals"). Tier-B already loops over boxed frames, and its strips loop over unboxed locals inside an executor with cold exits (`native-loop-strip.ben`).

**Design.** With the B1 tier, every function body, loops included, is a light-frame function, so B2 is the general form of the strip exit:

- **Back-edge poll.** At every taken backward jump, use the cached poll, as the VM and today's executors do. On a trip, go to the back-edge exit stub: box the loop-carried unboxed locals into their slots, set the PC to the *unexecuted backward jump* (the strip's rule: the boxed jump polls again in the VM, with `RESUME_NO_USEVAL | RESUME_NO_SKIP`), and unwind with `INTERRUPT`. When the scheduler resumes the fiber, the VM re-enters the executor at that PC (the existing resume prologue, `vm.c:2347-2360`). Native locals are rebuilt from the slots by the resume label's loads.
- **Poll batching.** The strip's chunked poll accounting (reserve 128, prove that the first `cap-1` polls cannot trip, perform the last one for real) is reused unchanged for counted loops. Ordinary loops use one cached poll per back edge, about two instructions.
- **Re-entry cost.** A resume after an interrupt enters at the loop header label and reloads and unboxes the carried slots once per resume. That is negligible at a quantum of 200+ polls, and less with the time-based slice.
- **Tier-A kernels with loops.** Tier-A's typed loop bodies are emitted as the unboxed body of a light-frame function instead of a frameless kernel. The wrapper and rebinding route stays only for existing loop-free leaf kernels (open question Q5). This removes the "loop requires resumable VM quantum polls" refusal class without a new mechanism.

**What stays refused in B2.** Nothing is refused for having a loop. A loop whose body has a non-modelled op exits at that op, as executors do today.

---

## 4. B3: speculation and deopt

### 4.1 Model

There is one mechanism: **exit before the PC through a generated stub.** A deopt is an exit whose guard was speculative rather than required. No VM frame is ever "reconstructed" from opaque machine state. Native code is compiled from the same bytecode with the same slot assignment, and tagged values are written through. Rebuilding the frame therefore only means boxing the unboxed C locals into their own slots, plus pushing frames for inlined callees (§4.5).

### 4.2 Deopt metadata

For each exit point `e`, the emitter knows:

- `pc(e)`: the bytecode PC of the unexecuted instruction. For a back edge this is the jump itself. For a call it is the call PC.
- `unboxed(e)`: for each slot whose current value is in a C local, the slot index, the C local and its representation (`double`, `int32`, `int64` under an exactness proof, or `bool`).
- `inlined(e)`: the list of inlined activations (callee closure value, the caller's call PC, the callee's slot map), outermost first.
- `pending(e)`: arguments already pushed for an unexecuted call (the `push`/`call` split the recursive executors handle, `native-recursive-executor-design.md` §3).

The emitter turns this into a straight-line, cold C block:

```c
nx_exit_37: /* pc 37, 2 unboxed, 0 inlined */
    s[4] = bender_wrap_number(d4);
    s[6] = bender_wrap_boolean(b6);
    NF_EXIT(37, NF_UNWIND_VM);  /* sets frame pc, cx->status; returns */
```

No tables are interpreted at run time. Stubs at the same PC with the same unboxed set are shared. The metadata itself is also written into the per-build `-native/` directory as data (`native-exits.jdn`) for golden tests and for the differential harness (§7). That file is a build artefact, not a flag.

### 4.3 Hard facts, soft facts and guard placement

- **Hard facts** are proven by S2 or by local ops (for example, `mkarr` yields an array). They are used without guards.
- **Soft facts** come from PGO profiles (A4) or from S2's "likely" information (for example, `node|nil` where the nil arm is a base case). Each one gets a guard and an exit.
- Guard placement rules:
  1. **Parameter guards** go at the IEP of a specialised copy only when some caller is not proven. The XEP's copy selection is itself a guard.
  2. **Use-site guards** go at the first use that dominates other uses of the same value. A guard can be hoisted to the function entry or the loop preheader when the value is invariant and no effect lies between the guard's old and new positions. An effect is any store, call or allocation. Hoisting across effects would require replay; this design never replays.
  3. **Load guards** go after a load from a heap object whose element or field type is soft. An example is an array element profiled as always `number`.
  4. **Callee identity guards** go at call sites resolved by S1 when the binding is not provably constant (§5.2).
- **Deopt storms.** Each speculative exit stub increments a per-copy counter (thread-local, like the existing `nx_*` telemetry). If exits exceed `max(64, entries/64)` in a process, the runtime clears the copy's "enabled" bit in its descriptor. The XEP then selects the generic copy, which uses only hard facts and tag dispatch. AOT builds do not recompile. A JIT (A3) could, and the counters are the trigger it would read. This needs no flag (open question Q3).

### 4.4 Interaction with PGO (A4)

The profile row fields that exist today (`callgraph-profile.ben`) are per-parameter type masks, `:elems`, per-PC receivers, `:keysets`, `:shapes`, `:mins`/`:maxs` and signatures. B3 uses them as follows:

- A unanimous parameter type becomes a soft parameter fact (today it seeds `pts`).
- Per-PC receivers become use-site speculation, for example a table receiver at a keyword call versus a record.
- `:keysets` become closed-table speculation for the table inline cache.
- Signatures choose which S3 copies to emit and in what order (§4.6).

Two additions are needed. Each bumps the profile format version, which per A2 means re-profiling:

- `:lens`: a small histogram of observed array or tuple lengths per receiver PC and per parameter (up to 4 buckets plus "other").
- Record type identity in receiver and parameter observations: the `(module, name, fields)` key, never the process-local id.

Without a profile (a cold build, and the default panel column today), speculation uses only S2's hard facts and a small set of static likelihoods ("arithmetic operands are numbers"). A miss costs one exit per call, not a deopt of the whole copy, until the storm rule fires.

### 4.5 Inlining and frame reconstruction

Native-only inlining of small known callees (S1 single target, at most about 40 bytecode instructions, no `NEEDSENV`) is allowed when every exit inside the inlined body can materialize the callee frame. In that case `inlined(e)` lists it. The stub writes the caller's slots, sets the caller's PC to the call PC, pushes the callee frame (header from the known closure value, arguments, the callee's slots from its locals, nil for unwritten slots), and sets the callee's PC to the exit PC. The recursive-executor materializers (`f_write_j`) already do this for virtual frames. If the callee closure value is not available as a constant or in a slot, or the body contains a boundary call, the callee is not inlined; it uses a light-frame call instead.

### 4.6 Specialised copies at run time

Each copy is an IEP with its own unboxed signature and exits. All copies of `F` exit into the **same generic bytecode** at the same PCs. Specialisation therefore never changes bytecode, the debugger view or stack traces. This removes most of the usual deopt complexity.

---

## 5. S1–S3: whole-program analysis

### 5.1 Where it runs, its input, its cost

- **Where.** A new callgraph phase, `run-flow`, runs after `run-inference` and before emission (`callgraph.ben` phase order). It lives in new modules (§6). Its results go into `callgraph-state.ben` as `flow-facts`, and also into `-native/native-facts.jdn` for golden tests.
- **Input.** The same disassembled funcdefs the callgraph already uses (`(disasm f)`, `callgraph-units.ben`), the static call map (`callgraph-walk.ben`), hints, and profile rows. There is no new source-level IR. The analysis builds a per-function CFG of basic blocks over the disasm.
- **Core library.** `boot.ben` functions such as `map` and `reduce` are funcdefs and are analysed when reachable. Cfunctions use hand-written transfer summaries in `flow-core.ben`. Each summary gives the arity, the result shape as a function of argument shapes, and effects (allocates / may raise / may yield / mutates argument *k* / escapes argument *k*). A cfunction without a summary is treated as returning top and escaping its arguments.
- **Budget [H, to be measured].**
  - At most 300 ms added to the AOT build of each extended-suite program. The whole AOT plus native build is about 1 s today for `lru` (agent probe on a loaded machine).
  - At most 15% of AOT time on large inputs, such as AOT-compiling the tools themselves.
  - The worklist counts abstract transfer steps. When the per-program cap is exceeded, the remaining functions fall back to today's `infer.ben` results, which are coarser but sound. The build never fails or slows without bound.
  - The analysis is Bender code running in the VM, or AOT-compiled once the tools themselves go native, so its data structures should use arrays and integer ids rather than tables keyed by tuples.

### 5.2 S1: control-flow analysis

- **0-CFA** (monovariant). One abstract closure per funcdef. Function values flow through slots, parameters, returns, upvalues (`ldu`/`setu` of captured cells, keyed by funcdef and env index), array, tuple and table elements (by allocation site, §5.3), and the summaries of core cfunctions (`map`, `apply`, `sort` comparators). Each call site gets a set of possible callees.
  - A single target that is a constant `def` binding becomes a direct light-frame call guarded by identity. The guard costs two loads and stays, because AOT images can still `set` or redefine bindings through the environment.
  - A single target with a small body is a candidate for inlining (§4.5).
  - Several targets give a small tag switch on `def->native_code` with an IEP call per arm, plus a generic fallback.
- **Open-world boundary.** These are treated as *escaped*:
  - values passed to unsummarised cfunctions, `eval`, `compile`, `require` at run time, environment tables, or fiber and thread boundaries (marshal);
  - top-level bindings exported from a module.

  An escaped function can be called by unknown code, so its parameters are top at the XEP. Its IEP copies are still specialised for the known internal call sites. The XEP's tag guard selects among them, so soundness never depends on the closed-world assumption.
- **Selective k-CFA.** Contexts are added only where 0-CFA merges and the merge matters:
  - a function is *higher-order* if one of its parameters flows to a callee slot;
  - its call sites pass different closure sets;
  - and its body is at most 200 instructions.

  For such functions the analysis uses 1-call-site sensitivity, capped at 8 contexts per function. A cheap pre-pass ranks candidates by expected payoff (loop depth, profile weight) and spends the context budget in that order. This is the "introspective" selectivity approach: precision goes where a cheap analysis shows it is needed.

### 5.3 S2: shape inference

**Lattice.** An abstract value is a union of up to 4 *shapes*, plus top:

| Shape | Refinements |
|---|---|
| `number` | exact-int32, int53, double; range (S4 later) |
| `nil`, `true`, `false` | — |
| `keyword`/`string`/`symbol` | a small constant set (at most 8) or "any" |
| `array@S` | `S` = a set of allocation sites; per site: length (exact / range / unknown) and an element summary (a per-index tuple of abstract values when the length is at most 8 and fixed, otherwise one joined element value) |
| `tuple@S` | as array, immutable, so the length is always fixed |
| `table@S` | a closed key set (keyword → abstract value) or open; prototype none/unknown |
| `record@T` | a set of record types, with field summaries from the layout |
| `closure@F` | a set of funcdefs (S1) |
| `cfunction@C` | a set of known cfunctions |
| other pointer types | buffer, fiber and abstract, without refinement |

- **Heap abstraction.** There is one abstract object per allocation site, which is the standard 0-CFA heap model; Stalin uses an equivalent one. Allocation sites are bytecode `mk*` ops and summarised constructors such as `array/new-filled` and `table/new`. Recursive structures stay finite automatically. For binarytrees, the leaf array site `A1` gets elements `{nil}`, and the node site `A2` gets `{nil, A1, A2}` (through `put`). `bottom-up-tree` returns `array@{A1,A2}`, which has length 2.
- **Mutation.** Stores into an abstract object weakly update its summary. An object that escapes to unknown code goes to top (open keys, unknown elements, unknown length).
- **Resizing.** Ops that can change an array's length are `array/push`, `array/pop`, `array/remove`, `array/insert`, `array/concat`, `put` beyond the count, and `setlen`. Any of them reaching an object's site, or the object escaping, clears "fixed length". This is the minimal part of S8 that S2 needs; the full S8 comes later.
- **Flow sensitivity.** Facts are computed per basic block with joins, not in one forward pass as `infer.ben` does. Branch conditions refine: `if x` removes `nil` and `false` in the then-branch, `nil?`/`number?`/`array?`/`=` tests narrow, and `(t 0)` truthiness narrows the loaded value. This handles nil-unions as first-class types.
- **Interprocedural.** Parameter facts are the join over the S1-resolved call sites in the current context. Return facts are the join of the returns. The fixpoint is a worklist over functions, with widening after 3 visits per (function, context) on numeric ranges and on the size of union sets.
- **Soundness rule.** A fact about parameters or about heap contents reachable from parameters holds only for calls that the analysis saw. It is used without a guard only in an IEP that is called solely from proven sites. In the XEP it is a guard. Facts derived purely from the function's own ops hold everywhere.
- **Effect on the current refusals.**
  - "return type not proven" and "param type not in the ABI set: unknown/any" no longer refuse anything; they only lower how much a copy is specialised.
  - "slot mixes nil/long/array" becomes a union-typed slot held tagged.
  - "branch condition is number not bool" becomes inline truthiness.
  - "zero-arity thunk" stays in the VM, because it runs once.

### 5.4 S3: polyvariant specialisation

- **Contexts.** Each function collects the tuples of abstract parameter values seen at its call sites (after S1 and S2, under k-CFA contexts where they exist). Each tuple is projected onto a *codegen signature*: the representation per parameter (`double`, `int32`, `bool`, raw array or record pointer of a known site class, or tagged) plus the facts that change emitted code (fixed length, closed key set).
- **Copies.** Contexts with equal codegen signatures merge. Copies are ordered by profile weight (A4) when a profile exists, and otherwise by static loop depth and recursion. Copies are emitted until the budget runs out.
- **Budget.** At most 4 copies per function. Total generated C for specialised copies may be at most 2× the size of the generic native output. The generic tagged copy always exists, and the XEP falls back to it. The budget is a constant in the tools, not a flag (open question Q1 covers the size target).
- **Call sites.** A site whose argument facts match a copy calls that copy's IEP directly. If the facts are incomplete, it uses a guard and falls back to the generic IEP.
- **Return representation.** A copy whose return is proven `number` returns a `double`. Its callers then never box the value. For example, `item-check` returns `double` and takes a raw `BenderArray*`.

### 5.5 What we take from Stalin and SBCL

- **Stalin (Siskind)** uses whole-program flow analysis over a closed world, polyvariance by copying, representation selection that drops tags for monomorphic values, lightweight closure conversion and lambda lifting, and a C backend. Its trade-offs are no `eval` or separate compilation, and long compile times.
  - *We take:* one abstract object per allocation site; flow-driven representation selection; closure-flow results reused later for S6 (closure flattening and lambda lifting); and "emit C and let the C compiler finish".
  - *We do not take:* the closed-world assumption without guards (the VM and the XEP guards are the safety net); or unbounded analysis time (we have a step budget and a fallback to `infer.ben`).
  - A Stalin port for comparison (S11) is outside this document.
- **SBCL** derives types per function through constraint propagation, checks types where a declaration or derivation is not proven (safety policy), selects a representation per variable (boxed or unboxed TNs), and distinguishes the external entry point (argument checks, full call) from local calls within a component, which skip the checks.
  - *We take:* the XEP/IEP split (§2.2); checks inserted only where facts are not proven; per-slot representation selection; propagation of derived return types to callers; and fixnum-style inline fast paths with a slow path out of line.
  - *We do not take:* user type declarations as the main source of precision. Hints stay optional, and analysis plus profiles do the work.

---

## 6. Staged plan

Every step merges separately, after review, and keeps the build working. "Default-on" means automatic: there are no new user flags. Each step leaves the existing umbrella kill switch `BENDER_NATIVE_EXECUTORS=0` working, and adds no new environment variable. Benchmarks use the quiet-panel protocol from `todos.md`: raw milliseconds against Julia's best, a rebuild of `build/bender` after the merge, and any slowdown either explained by its cause or rejected. Every expected effect below is a hypothesis to be measured.

File-size rules (AGENTS.md): `tools/loop-executor.ben` (897 lines) is close to the ceiling and `tools/callgraph-tier-a.ben` (1371) is over it. **Neither grows**: new lowering goes into new modules, which these files call through one-line hooks. `src/core/vm.c` gets no new subsystems; the frame push/pop slow paths go into a new `native_frame.c`.

### Step 1 (detailed): admit the tree functions into Tier-B and lower small allocation natively

**Goal.** This is the smallest change that runs `bottom-up-tree` and `item-check` (and `make-tree`/`cal-hash`/`check`, and the lru helpers) as native executors, instead of interpreting them in `run_vm`. It uses the existing call machinery (`bender_native_call_enter` and `bender_native_edge_call`), so no new ABI enters the runtime yet.

**Changes.**

1. **`lds` admission.**
   - Lower `lds D` to `s[D] = bender_wrap_function(bender_stack_frame(s)->func)`. This is the current function object, as `vm.c` does, never a cached definition.
   - Emitter: a new module `tools/native-gen-self.ben`, called from `loop-executor-plan.ben`'s `allowed-op?` and from the body emitter. Runtime: add `JOP_LOAD_SELF` to the registry allowlist in `native_registry.c:126-182`; this is a small local edit.
2. **Automatic straight-line selection (no PGO).** A new module, `tools/native-gen-select.ben`, called from `callgraph-executors.ben`. A base-eligible function with no backward branch is selected when, in the static call graph, it is self-recursive or reachable from a loop body or recursive function that is itself selected. Selection never depends on profile counts, so cold builds behave like PGO builds. The entry cost model (`native-entry-admit.ben`) still trims entry bits; it removes, never adds.
3. **Known self and static callees use the existing direct edge** (`bender_native_edge_call`) at `lds`-proven and call-map-proven call PCs. Today that happens only at profile-selected continuation PCs. No new runtime code is needed.
4. **Native allocation.** A new module, `tools/native-gen-alloc.ben`, lowers these:
   - `mkarr`/`mktup` with at most 4 items, through `bender_array_n`/`bender_tuple_n`, called from the executor;
   - `array/new-filled` with argc 2, guarded by the exact `cfun_array_new_filled` pointer and a natural int count, through the same constructor the cfunction uses.

   The inline path from `gc_alloc_fast.h` comes in Step 2. Error order: a bad arity or count exits at the call PC before any effect. The GC gate follows the VM's post-call `maybe_collect` placement, and every live value is in `s[]` (executor rule).
5. **Array `put`/`puti` natively.** Tag, int and bounds checks, the store, and `bender_gc_barrier_value`, in a new module `tools/native-gen-store.ben`. A miss exits before the PC. This removes the per-node boundary exit in `bottom-up-tree` and `cal-hash`.
6. **Shift contract.** Emit the `shift_boundary_contract` for ordinary executors whose shifts are lowered exactly. This was the binary-trees `main` attach blocker in `binary-trees-native-refusal-analysis.md`. Check whether that blocker still applies at `94732d1e2` before changing anything.

**Files.**
- New: `tools/native-gen-self.ben`, `tools/native-gen-select.ben`, `tools/native-gen-alloc.ben`, `tools/native-gen-store.ben`. Each must stay under 300 lines.
- Hooks: `tools/loop-executor-plan.ben`, `tools/callgraph-executors.ben`, and one-line calls from `tools/loop-executor.ben`, which must not grow by more than about 10 lines.
- Runtime: `src/core/native_registry.c` (allowlist).
- Build lists: `BENDER_INSTALLED_TOOLS` in the Makefile and `meson.build`, and the amalgamation if it lists tools.

**Tests and gates.**
- `make test`, `make test-executors`, `make test-callgraph-golden`. The goldens change on purpose for programs with recursive functions; the diff is reviewed and then re-blessed with a written justification.
- New executor tests:
  - `lds` closure identity: two closures of one definition, each returning `lds`, compared with `=`;
  - self-recursion depth beyond the edge cap, so the trampoline and VM fallback run;
  - stack overflow error text and trace equal to the VM's;
  - an interrupt mid-recursion with quantum 1, giving identical output;
  - GC stress during native allocation (`BENDER_GC_VERIFY` builds);
  - a `put` out of bounds and on a non-array, giving the VM error and trace;
  - `array/new-filled` with a rebound name (identity guard), bad count and bad arity;
  - a fiber yield in a callee called from a native caller (`ev/sleep 0`), with the resume correct.
- Differential: the full extended suite, comparing outputs in VM and native modes byte for byte.
- `native-skip`/`native-executor` census before and after (D2): `bottom-up-tree`, `item-check`, `make-tree`, `cal-hash`, `check`, `get-hash`, `unlink`, `push-back`, `lru-get` and `lru-put` must now report `native-executor`.

**Benchmark expectations [H].**
- binarytrees 1566 → 1050–1250 ms. Interpretive dispatch of the two functions (about 22% of the run in the earlier decomposition) goes. The call protocol cost stays at about 6 ns per call over about 30M calls (about 180 ms), and executor entry and exit costs are added.
- merkletrees: a similar ratio.
- lru 5710 → 4500–5200 ms. Table work dominates there and is unchanged.
- sha256 and nbody unchanged within noise.
- **Reject the step** if any panel row gets more than 3% slower without an explained cause. One plausible cause is extra exits where an allocation guard misses.

**Risks.**
- Default-on selection changes the generated code for every program with recursion: compile time, binary size, `test-executors` duration.
- The executor's entry and exit overhead may exceed the dispatch saved for very small functions. The entry cost model must cover it.
- `edge_call`'s 16-frame cap at a recursion depth of 17 to 22.

**Stays refused or in the VM.** Vararg, named and struct-arg functions; `NEEDSENV` functions with nested closures; functions with nested defs; the module thunk; and Tier-A refusals, which do not matter here because the executor runs these functions.

### Step 2: light frames (B1 core)

- **Change.**
  - The direct C call path of §2.4: IEP per function (generic copy only), `NfCtx`, inline frame push and pop, return in a register, the `cx->status` unwind, the C-stack headroom test, and the inline `gc_due` safepoint with in-place collection.
  - Inline allocation via an exported `bender-native-alloc.h`, which wraps `gc_alloc_fast.h` with a layout-version check at `native_init` and fails closed on mismatch.
  - The existing `edge_call` remains the fallback for non-proven callees.
- **Files.**
  - New `src/core/native_frame.c` (slow paths: stack growth, collect-here, unwind bookkeeping, headroom).
  - New `src/include/bender-native-frame.h` (the inline push/pop, `NF_EXIT`, `NfCtx`).
  - New `src/include/bender-native-alloc.h`.
  - New `tools/native-gen-frame.ben` (the call-site sequence and IEP prologue/epilogue).
  - New `tools/native-gen-exit.ben` (exit stubs; trivial in this step because there is no promotion yet).
  - Build lists: Makefile, `meson.build`, amalgamation.
- **Tests.**
  - All of Step 1's.
  - Trace equality for errors raised at depth (a native caller, a native callee, a VM-owned error).
  - `debug/stack` after an error equal to the VM's.
  - A panic through 3 native C frames, then further calls on the same fiber, to check counters reset.
  - The C-stack headroom unwind at a recursion depth of 100k (it must match the VM's overflow behaviour exactly).
  - GC stress with an in-place collection inside a native chain.
  - Windows (MSVC) and Linux (GCC) CI builds of generated `native.c`.
- **Expected [H].**
  - Call cost about 6 ns → about 1.5–2.5 ns.
  - binarytrees → 750–950 ms; merkletrees similar.
  - The inline allocation saves the out-of-line `bender_gcalloc` chain (about 13 ns per node in the older decomposition) → another 5–10%.
- **Risk.** This is a frame-protocol change, so it needs a strong-tier review. Inline frame push must stay byte-identical to `funcframe` for the admitted shapes; a static assertion plus a differential frame-dump test cover that. A missed `gc_due` placement would only change GC timing, but a missed write-through would be use-after-free. Write-through is therefore unconditional in this step.

### Step 3: register promotion and exit stubs

- **Change.** Within each function, numbers and bools live unboxed in C locals wherever local (intraprocedural) facts prove them. Tagged values are written through. Exit stubs are generated from §4.2's metadata. Unboxed values stay unboxed across light-frame calls, because callees cannot touch the caller's C locals.
- **Files.** `tools/native-gen-exit.ben` (full stubs), new `tools/native-gen-repr.ben` (per-slot representation selection, reusing Tier-A's per-op lowering through calls into `callgraph-tier-a-ops.ben`; no edits to `callgraph-tier-a.ben`).
- **Tests.** A differential with exits forced at every PC (a test-build-only define, not an environment flag), for each extended-suite program. The `native-exits.jdn` golden.
- **Expected [H].** binarytrees → 650–800 ms; nbody and sha256 gain where today's executors box between ops.
- **Risk.** Wrong stubs corrupt frames silently, so the forced-exit differential is mandatory.

### Step 4: S1/S2 analysis, report-only

- **Change.** New modules:
  - `tools/flow-cfg.ben` (CFG over disasm);
  - `tools/flow-lattice.ben` (shapes, join and widen);
  - `tools/flow-core.ben` (cfunction summaries);
  - `tools/flow-solve.ben` (worklist, 0-CFA, allocation-site heap);
  - `tools/flow-facts.ben` (serialisation);
  - `tools/callgraph-flow.ben` (phase glue, like `callgraph-inference.ben`).

  It writes `native-facts.jdn`, and codegen does not change.
- **Gates.**
  - Facts must be at least as precise as `infer.ben` on every callgraph golden: an automated comparison where any regression fails.
  - Analysis time is logged, and the budget of §5.1 is enforced by a test on the tools' own AOT build.
  - Unit tests on small programs for nil-union narrowing, the binarytrees and merkletrees node shapes, closed table key sets in lru's `make-lru` (expected to come out open, because `put lru :head ...` writes known keys only; record whether it stays closed), and escape to an unknown cfunction giving top.
- **Expected.** No runtime change. Compile time at most +300 ms per suite program [H].
- **Risk.** Analysis cost written in Bender. Mitigations are the step cap and AOT-compiling the tools.

### Step 5: codegen consumes S2 facts (hard facts only)

- **Change.**
  - Remove proven tag and bounds checks.
  - Use raw pointer locals for proven arrays and records.
  - Use a single compare for nil-union truthiness.
  - Use the closed-key-set table cache.
  - Lower proven record field reads to offset loads, which is C#2 step 9 and replaces the Tier-A plan in `records-design.md` §10.
  - Lower number-key table get inline (B4 piece).
- **Files.** New `tools/native-gen-facts.ben` (fact queries for the emitters) and `tools/native-gen-table.ben`.
- **Expected [H].** binarytrees → 550–700 ms, merkletrees similar, lru → 2500–3500 ms. At this point allocation and GC dominate the tree rows.
- **Risk.** A fact the analysis gets wrong is a memory-safety bug, because a removed check can no longer catch it. Every fact used without a guard must come from a rule with a unit test. A test-build define re-enables all checks for an A/B comparison.

### Step 6: B2 completion and Tier-A folding

- **Change.** Tier-A loop kernels are emitted as unboxed light-frame bodies (§3). This retires the "loop requires resumable VM quantum polls" refusal class. "Branch condition is number not bool" and "slot mixes" disappear, because the general tier handles unions (B8).
- **Files.** New `tools/native-gen-loop.ben`, plus a hook in `callgraph-native-lib.ben`, which is 663 lines and has room.
- **Expected [H].** Gains on programs with numeric loops currently left in boxed executors. Neutral on the tree rows.

### Step 7: B3 speculation with PGO

- **Change.** Soft facts from profiles; guards and exits (§4.3); deopt-storm counters and descriptor disable bits.
- **Files.** New `src/core/native_deopt.c` (counters and the disable bit); new `tools/native-gen-spec.ben`; profile format additions (`:lens`, record identity) in `callgraph-profile.ben` with a version bump. The runtime profiler side needs a new module beside `vm_site_profile.c`, not growth inside it.
- **Tests.**
  - Adversarial inputs that violate the profile: the guard fires, the output is correct, and the storm rule disables the copy.
  - Mixed-type workloads give the same output as the VM.
- **Expected [H].** This depends on the PGO column (A5); the cold column is unchanged.

### Step 8: S3 polyvariant copies

- **Change.** Contexts, codegen signatures, the budget, XEP copy selection, and typed IEP returns (§5.4).
- **Files.** New `tools/flow-spec.ben` and `tools/native-gen-copies.ben`.
- **Gates.** Generated size within budget, measured on the suite and on the tools' own AOT build.
- **Expected [H].** The tree rows gain from `double` returns and raw pointer parameters: binarytrees → 450–600 ms (still GC-bound). Library-heavy programs gain from specialised `map`/`reduce` copies.

### Step 9: selective k-CFA and native inlining

- **Change.** §5.2's 1-call-site contexts; §4.5 inlining with frame reconstruction in stubs.
- **Files.** New `tools/flow-kcfa.ben` and `tools/native-gen-inline.ben`. This should reuse `native-inline-tree.ben` where it fits, without growing it beyond 500 lines.
- **Expected [H].** Gains on higher-order code and small accessors; little effect on the tree rows.

### Step 10 (optional, after measurement): lazy frames for non-failing leaves

This generalises Candidate B: a light frame is materialized only on unwind or safepoint, for functions whose ops cannot fail and which contain no safepoint except polls. `item-check` after Step 5 is such a function. It should be pursued only if Step 8's profile still shows frame push and pop as a top cost.

### Dependencies outside this document (needed for Julia parity on allocation rows)

- C#13 top-pointer caching and a true bump path (nursery pages).
- Minor-time reclamation, which earlier required an owner decision on GC policy and finalizer timing (`binary-trees-gap-design.md` C7).
- C#2 step 10, the record variants of the tree programs.
- S5 escape analysis (C#11), which builds on S2's allocation-site model.
- [H]: after Step 8, binarytrees is still about 2× Julia unless the GC track lands.

---

## 7. Verification strategy (all steps)

- **Differential harness** (new, `test/native-differential/`):
  - every extended-suite program and every executor test runs in VM and in native mode, comparing stdout, exit code and error text with the full trace;
  - a forced-exit mode (a test-build define) takes every exit stub once per PC.
- **GC.** `BENDER_GC_VERIFY` builds, the asan-arena script, and stress collection at every safepoint (a test-build define).
- **Interrupts.** Quantum 1 runs; the time-based slice; fiber yield in callees; `ev` channel waits inside native chains.
- **Goldens.** `make test-callgraph-golden`. Every intentional output change is reviewed and re-blessed in the same commit with a reason. `native-facts.jdn` and `native-exits.jdn` become golden files for small fixtures.
- **Cross-platform CI.** Linux x86-64 GCC, Linux arm64 GCC or Clang (`POINTER_SHIFT=2`), Windows x64 MSVC, and macOS arm64 Clang.
- **Panel** after every merged step, with the `native-skip`/`native-executor` census and a sampling profile (D2).

## 8. Cross-platform and "automatic" constraints

- Generated C stays C99 plus guarded extensions.
  - Statement expressions, `__builtin_expect`, `__attribute__((cold))` and `always_inline` appear only behind macros with MSVC fallbacks (plain expressions; `__forceinline`). Computed goto is not used; the switch-based PC entry already exists.
  - FP strictness uses the existing GCC and Clang pragmas plus MSVC `#pragma float_control(precise, on)` and `#pragma fp_contract(off)`.
- No 16-byte struct returns (§2.4). No dependence on `musttail`. Return values use registers on SysV, AAPCS64 and Win64 alike.
- The C-stack headroom check uses portable address comparison against fiber stack bounds, which the runtime records for both mmap'd stacks and the main thread.
- TLS goes through the existing `BENDER_THREAD_LOCAL` and is read once per entry.
- Pointer unwrapping uses `BENDER_NANBOX_64_POINTER_SHIFT`, so arm64 Linux and Windows on ARM work.
- **Exported inline runtime headers** (`bender-native-frame.h`, `bender-native-alloc.h`) carry a layout version. `native_init` compares it with the runtime and refuses native code on mismatch (fail closed), so mismatched toolchains degrade to the VM instead of crashing.
- **Automatic.** No new user flags or environment variables. Selection, analysis and specialisation are default-on. Developer A/B switches exist only as compile-time defines in test builds. The existing `BENDER_NATIVE_EXECUTORS=0` remains the single run-time escape hatch. The many existing per-feature environment switches in `loop-executor.ben` and `callgraph-executors.ben` are candidates for removal once each is subsumed. That is listed as follow-up, not done here.

## 9. Open questions for the owner

1. **Q1. Code size and compile-time budget for default-on.** Admitting every function, plus up to 4 copies at no more than 2× generic size, grows `native.c` and AOT time. Proposed limits: AOT time at most +25% and binary size at most +50% on suite programs. Approve these, or set others.
2. **Q2. Introspection fidelity.** Is it acceptable that `debug/stack` slot contents can differ only *during* native execution, which is not observable without a debugger, and the debugger disables native code? After any error, yield or interrupt the frames are VM-exact.
3. **Q3. Deopt-storm policy.** In AOT images a specialised copy that keeps missing is disabled for the rest of the process, with no recompile. Approve this, or require a JIT (A3) recompile path first.
4. **Q4. Identity guards on `def` bindings.** The proposal keeps a two-load identity guard on every S1-resolved call, because bindings can be redefined at run time. The alternative is to declare top-level `defn` bindings in AOT images immutable and drop the guard, which saves about 1 ns per call [H] but changes semantics. Recommendation: keep the guard.
5. **Q5. Tier-A wrapper rebinding.** Today `mkimage` renames a natively compiled `defn` to `<name>%boxed` and rebinds the name to a cfunction wrapper, which is user-visible (`(type f)`). The general tier keeps functions as functions. Retire the rebinding route once Step 6 covers its kernels? Recommendation: yes.
6. **Q6. Profile format bump.** Adding `:lens` and record identity forces re-profiling once (A2 semantics). Approve?
7. **Q7. GC track priority.** Allocation-row parity needs GC policy changes (minor-time reclamation and finalizer timing, or nursery pages). Which should run alongside Steps 2–5?
8. **Q8. Default-on in Step 1 before light frames.** Step 1 changes codegen for every recursive program, for a modest gain [H]. Merge it default-on immediately (recommended, since it is automatic and reversible with `BENDER_NATIVE_EXECUTORS=0`), or land Steps 1 and 2 together?
9. **Q9. `BENDER_NO_NANBOX` and 32-bit targets.** Proposed: the general tier only on 8-byte `Bender` configurations (NANBOX_64 and NANBOX_32). NO_NANBOX keeps today's executors. Approve?
10. **Q10. Panel acceptance for steps that trade rows.** Every step has a "no row more than 3% slower without an explained cause" rule. Should a step that speeds up tree rows a lot but slows a numeric row by 3–5% be merged?

## 10. Uncertainties stated plainly

- Every millisecond figure in §6 is an estimate. It is derived from the older binary-trees decomposition (`binary-trees-gap-design.md`, which predates inline small arrays) and from Candidate B's instruction counts. None was measured for this design.
- Whether the executor entry cost model admits the small tree functions at all, after Step 1, is unknown until it is measured.
- The analysis time in Bender for real programs (the tools, `boot.ben`-heavy code) is unknown. The step cap makes it safe but not necessarily precise.
- lru's table cost may be dominated by the hash function and probe structure rather than by dispatch. The inline number-key path is a hypothesis to test first with a microbenchmark (B4's "measure first").
- sha256's remaining gap is B6 (u32 unboxing and bit ops), which this document only touches through representation selection.
