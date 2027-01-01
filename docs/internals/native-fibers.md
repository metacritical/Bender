# Native-stack fibers, M:N threads, and the precise collector

This document records the direction for bringing Bender's runtime to native
fibers and threads with its own GC, so that Bender programs can eventually
be compiled ahead of time without the interpreter underneath.

The end state looks like this:

```
Ruby-like "BenderThread" ── green thread ── runqueues/monitor/SIGURG preemption
        │
        ▼
Fiber ──── owns a native C stack + context record (one-shot per entry)
        │
        ▼
bender VM runs its fiber on that native stack
        │  values / frames stay in the fiber's growable buffer (Phase 1: kept;
        │  Phase 2: frames live in the VM state, values in the buffer)
        ▼
Precise collector: precise, non-moving, explicit roots,
object heap + immutable-string heap with marker bytes
```

## Why the runtime must change

Bender's existing `BenderFiber` is stackless: since Bender is an interpreter, a
fiber needs to suspend its *VM*, not its C call chain, so suspension parks by
longjmp out through `vm_return` and re-enters `run_vm` at a committed PC. That
works because a resumed fiber never has live C frames from its previous run.

But for AOT-compiled code, locals and VM frames will live in C frames on the
fiber's own stack. A fiber then needs its own C stack so that:

- yields/resumes can freeze a C stack instead of unwinding it,
- a compiled function's local variables have a stack to occupy,
- the GC can treat the VM buffer and C roots independently (Phase 2).

The interpreter is embedded inside the same fibers for `eval`/dynamic fallback,
so this substrate change must preserve full interpreter semantics.

## Phase 1 — native-stack substrate (DONE)

Goal: each `BenderFiber` runs its VM entry on its own allocated native C stack.
Suspension remains a logical unwind (VM frames still live in `fiber->data`,
longjmp-based signal dispatch unchanged), so *semantics are identical* to
today; only the physical stack used by that fiber's C calls changes.

Status: implemented on the `bender` checkout; full suite passes
(4318/4318 incl. a new `test/suite-native-fiber.ben`, 28 tests), on both
`-O0 -g` and default `-O2` builds.

Pieces (all in `src/`):

1. `bender_fiber_ctx_*` (`src/core/fiber.c`, decls in `src/include/bender.h`) —
   portable coroutine context switch: fast
   register swap on x86_64/aarch64, `swapcontext()` fallback elsewhere.
2. `BenderFiber` gains: `native_stack`, `native_stack_base`,
   `native_stack_size` (2 MiB usable + 64 KiB `PROT_NONE` guard via mmap),
   `ctx` (resume point), `resume_ctx` (switch-back target), `in_value`,
   `out_payload`, `out_signal`.
3. `BenderVM` gains `base_ctx`: landing slot for continues from host code.
4. `continue` moves its tail `run_vm` call into the fiber's own trampoline
   (`bender_fiber_trampoline` in `src/core/vm.c`); every `bender_try` jmp_buf
   now lives on the fiber's native stack, so no longjmp crosses stacks.
5. `bender_mark_fiber` (`src/core/gc_mark.c`) marks the new `in_value` /
   `out_payload` slots (plus `interrupt_value` since M4b-1);
   unmarshalled fibers get stacks via
   `bender_fiber_ensure_native_stack` (`src/core/marsh.c`).
6. VM frames/memory model (`fiber->data`, `BenderStackFrame`, fiber marshal)
   kept as-is.

### Windows x64 stack bounds

The Win64 switch saves the thread's current `NT_TIB.StackBase` and
`StackLimit` with its nonvolatile registers and restores both from the
incoming stack. This lets a same-stack `longjmp` see the active fiber's
range. Both the GNU assembler and MASM implementations use the second and
third home slots, 256 and 264 bytes from the saved SP. On first entry
the range runs from the allocation base to its 16-byte-aligned top.
The dummy return stays at offset 248. `BenderFiberCtx` still contains just
the SP. The thread retains ownership of `DeallocationStack`.

Run `build_win` then `build_win test-context` in a clean x64 Visual
Studio developer prompt. With a MinGW x86-64 build, run
`make test-windows-fiber-bounds` with the same compiler and `RUN` as the
build. The fixture checks nested resumes, a C-frame yield, `longjmp`,
reset, re-entry on the shared stack and the host bounds after each return.
When using Wine, leave SEH errors visible and check the log as well as
the exit status.

These checks cover frames executing on a switched stack. Asynchronous
unwinding inside the switch itself, sanitizer stack registration and
hardware shadow stacks require separate support. Windows stacks remain
fixed-size allocations. Bounds support and tests AI-authored by OpenAI
GPT-6.3 Astra.

Pitfalls found while porting (all fixed, with regression tests):

- Double `bender_try_init` in the trampoline leaked `vm.stackn` (+1 per
  resume → "C stack recursed too deeply" at boot). `bender_try` already
  inits; call it once.
- `bender_deinit` runs *inside* a fiber (`os/exit` from a script), so
  `clear_memory` must not `munmap` the executing fiber's stack —
  `bender_fiber_native_stack_free` skips `bender_vm.fiber` (leaks one mapping
  at shutdown, safe).
- Unmarshalled fibers bypass `fiber_alloc`; resume would swap into a
  garbage SP. Fixed via `bender_fiber_ensure_native_stack`.

(Phase 1.1a swap-suspension + 1.1b C-yield proof, both done — see below;
Phase 2a root discipline + stress verification, done — see below;
Phase 2b collector swap, Phase 3 threads — later.)

## Phase 1.1 — swap-suspension through live C frames (DONE)

Goal: a suspension (yield, user signal, debug, ...) that reaches C code
on the fiber's stack freezes the whole C chain with a context switch
instead of coercing to `"coerced from yield to error"`. Resume continues
the frozen chain transparently. Previously, `bender_call` (cfunction
calling back into yielding Bender code: `string/replace` with fn,
`peg/replace`, `io` writers, `ffi` callbacks) turned any non-OK signal
into an error; now only ERROR unwinds (longjmp, unchanged), everything
else suspends.

Status: implemented on the `bender` checkout; full suite passes
(34/34 suites, incl. `test/suite-native-fiber.ben` 47/47 with 6 new
swap-suspension tests 11–16), on both `-O2` (default) and `-O0 -g`
builds. AOT spike oracle (`tools/bender-diff.ben`) still `same` × 5.

Mechanics (all in `src/`):

1. Register exchange (`src/core/vm.c`): the VM dynamic registers always
   describe the running party. `bender_continue_no_check` parks the
   caller into its fiber (or `bender_vm.base_*` for host code) and loads
   the target's parked registers; `bender_suspend_swap` and the
   trampoline publish path do the inverse. Parked per fiber:
   `signal_buf`, `return_reg`, `coerce_error`, `stackn`, `gc_suspend`
   (`BenderFiber.saved_*` in `src/include/bender.h`, host slots in
   `src/core/state.h`). The GC lock counter and recursion depth ride
   along, so each context keeps its own balanced counts.
2. `bender_call` (`src/core/vm.c`): a nested `run_vm` returning a
   non-OK, non-ERROR signal suspends via `bender_suspend_swap`; each
   resume re-enters the nested VM with the resume value (flags cleared
   for trampoline-identical delivery), so the yielding function runs to
   completion and C callers observe an ordinary call. A smuggled signal
   on resume (cancel) is consumed like `run_vm` entry: ERROR unwinds
   from inside the nested computation, anything else re-propagates
   outward. Fallible work (`bender_gcroot`) in the resume path stays
   above the exchange, where the caller's signal chain is live.
3. Fresh/unmarshalled fibers park zeroes (`fiber_reset` in
   `src/core/fiber.c`, `src/core/marsh.c`); the trampoline's `bender_try`
   establishes their chain on first entry as before. `suspend_mode`
   records the resume path (0 = re-enter `run_vm` from the trampoline,
   1 = swap into the frozen C stack); the trampoline resets it on every
   publish. `resume_fiber` (marked in `src/core/gc_mark.c`) identifies the
   resumer for the exchange.
4. Errors keep exact legacy semantics (longjmp to the nearest try, frame
   and try-state handling untouched); `(signal :yield)` via longjmp
   still coerces (freezing needs the return path — documented).

Pitfalls found (all fixed, with regression tests):

- Resuming must continue the nested VM, not inject the resume value as
  the call result — otherwise the yielding function's remaining opcodes
  never run (first yield worked, completion was wrong).
- `string/replace` replaces the first match only (`replace-all` for
  all): "X-a" is correct parity, not corruption.
- `peg/replace-all` returns a buffer; test assertions must `string` it.

## Phase 1.1b — C-callable yield + call-chain proof (DONE)

The interpreter's `fiber->data` frames stay where they are (the flat
`run_vm` loop is load-bearing; Phase 4 adds a codegen path beside it
rather than converting it). What 1.1b proves instead is the property
AOT needs: arbitrary C call chains on the fiber stack survive
yield/resume with locals intact.

Status: implemented; `make fibertest` green (17 checks) plus full suite
34/34 on `-O2` and the C test binary itself also green under `-O0`.

Pieces:

1. `bender_fiber_yield(v)` (`src/core/vm.c`, decl in
   `src/include/bender.h`) — suspend the current fiber from any C code
   on its stack (cfunctions, nested `bender_call` frames, future AOT
   frames). Returns the resume value. A smuggled signal on resume
   (cancel) is consumed like `run_vm` entry: ERROR unwinds with a
   longjmp through the C frames, anything else re-suspends outward.
   Panics with no current fiber. Values in C locals follow the usual C
   API contract across suspension: root them or keep them in VM slots —
   the collector cannot see the frozen C stack (explicit motivation
   for Phase 2's root discipline / conservative stack scan).
2. `tools/fiber-c-test.c` — embedder proof program (also the AOT host
   shape): direct C yield ×2 with canary/checksum/string locals,
   3-deep nested C frames frozen and resumed with value plumbing,
   rooted table surviving two mid-suspension collects, cancel payload
   through C frames, clean marshal refusal for C-frozen fibers (still
   resumable after), no-fiber panic. Wired as `make fibertest`.
3. `test/suite-native-fiber.ben` 11–16 cover the same paths from
   Bender (`string/replace`, `peg/replace` callbacks).

## Phase 2 — GC swap (option B+C)

- Collector discipline: precise mark/sweep, explicit
  `BENDER_GC_ROOT`-style roots (include a string marker-bit heap), per-worker
  root arrays.
- The collector's root walks become: fibers' `data` buffers as today (until
  Phase 1.1), each fiber's native-stack ranges as root objects, plus explicit
  roots from the generated code.
- The current `bender_gcmark`-from-`bender_vm` traversal goes away; the VM-local
  state is reached through explicit roots instead of scanning `bender_vm.fiber`.

Storage half done (see aot-plan.md 2b-i/2b-ii/2b-iii): scoped shadow roots,
immutable-string heap split, size-class slab pages behind `gcalloc` —
same lists/mark/sweep/deinit semantics throughout. Policy half done:
page-granular generations (age + dirty per slab page), write barrier in
the table/array store primitives, minors that skip old-clean tables and
arrays, never skipping while a compilation is active.

### Phase 2a — root discipline + stress verification (DONE)

Before swapping the collector, prove every live value is reachable
explicitly. Shipped on this checkout; full suite green on `-O2` and
`-O0 -g` (35/35 incl. new suites), AOT oracle still `same` × 5:

1. `test/suite-gc-stress.ben` (21 tests): allocation churn across every
   value kind at a tiny collection interval, incl. C-frozen suspensions,
   marshal round-trips, closures, ev. Runs in the normal `make test`.
2. Bugs found by stress and fixed (all pre-existing latent windows, most
   widened by swap-suspension letting collections run while C-frozen):
   - `peg/replace*` working set (`ret`, captures, scratch, tags, peg,
     extra args) unrooted across `bender_call` — pinned in
     `peg_cfun_init`/`peg_cfun_deinit` (`src/core/peg.c`).
   - `print`-to-function buffer unrooted across `bender_call`
     (`src/core/io.c`).
   - Scratch freed live by every collection (`bender_free_all_scratch`
     in `bender_collect`): scratch lifetimes belong to their C scopes, so
     collections no longer reclaim it (still reclaimed at shutdown).
   - Macroexpansion results in unrooted C locals swept mid-compile
     (later siblings compiled to nils): pinned via `c->pins`
     (`src/core/compile.[ch]`), macro fibers rooted in `macroexpand1`.
   - `def`/`var` attribute tables unrooted across value compilation
     (crashed in `defleaf` table_put): pinned in `handleattr`
     (`src/core/specials.c`).
   - Compiler scope state (consts/syms/nested defs in scratch vectors)
     unrooted across nested macro-fiber collections (compiled wrong code
     nondeterministically): the collector now walks the VM compiler
     stack (`BenderVM.compiler_stack`, pushed/popped in
     `benderc_init`/`benderc_deinit`) marking env, lints, result def,
     scope consts/symbols/nested defs (`bender_mark_compiler` in
     `src/core/gc_mark.c`).
   - `marshal`/`unmarshal` state (buffers, lookup vectors with raw
     def/env pointers) unrooted: collections suspended for the whole
     operation with panic-safe re-raise (`src/core/marsh.c`).
3. New invariant: starting a fiber on a half-built function aborts with
   a stacktrace (`bender_fiber_reset`, `src/core/fiber.c`) instead of
   crashing later in `run_vm`.
4. `make fibertest` (17 C checks) and the AOT oracle cover the
   suspension paths; `tools/bender-aot.sh` unchanged.

Closed: the extreme-pressure (`gcsetinterval 2048`) `suite-boot`
behavioral asserts (`match 9`, `issue 463`) no longer reproduce —
verified green at `2048` across suite-boot/peg/ev/marsh/thread/
gc-stress/native-fiber, plus suite-boot at `512` and suite-thread at
`1024`. Never explained by a targeted fix (likely the 2b-iii rooting
discipline plus layout shifts); if it ever recurs, suspect an unrooted
value in macro/quasiquote paths first.

## Phase 3 — threads

Port `bender_ev`/`ev.c` replaced by an M:N scheduler (`sp_sched.c` analogue):
green threads as fibers + scheduling record, work-stealing run queues,
`SIGURG` preemption at interpreter loop poll points, scheduler-aware I/O
parking for blocking ops, `Thread.new`/`join`/`kill`/`[]` API.

### Phase 3 slice — thread/new + thread/join (DONE)

Mechanics (`src/core/ev.c`): `BenderThreadHandle` threaded abstract
(owner VM, done/joined/is_error, result Bender, waiter fiber; mark covers
result + waiter; no per-thread state so gcperthread is NULL) plus,
since M2, a gcrooted monitor list (`[chan tag]` pairs, tombstonable
via refs since M2b, delivered best-effort on the completion path,
freed/unrooted on delivery or handle free); worker args
(`BenderThreadNewArgs`: marshalled input, handle, owner, flags — mirrors
`cfun_ev_thread` layout minus supervisor); worker runs `bender_init`,
unmarshals registries + function + arg, `bender_fiber` (error/user masks),
`bender_schedule` + `bender_loop`, captures `fiber->last_value` + status
(DEAD ok / ERROR err / else "did not complete" err), marshals to a
malloc'd copy (fiber + result rooted across the copy), posts
`BenderThreadCompletion` to the owner, `bender_deinit`s. Completion runs on
the owner: unmarshals, stores, unroots join's roots, schedules the waiter
with the value (or cancels with the error), drops the ev refcount and the
worker's handle ref. `thread/join` fast path (done) consumes inline;
slow path claims (`joined=1`), records waiter, roots, `bender_await`s —
like channel ops, the cfun never resumes after await, the result arrives
as the call's value. `thread/alive?` (owner-checked, `!done`) polls
without blocking. `(thread/join h timeout)` arms `bender_addtimeout`:
expiry cancels the waiter (timeout error, rejoinable later); delivery
and reclaim key off `waiter_sched` (every schedule bumps `sched_id`),
so a resumed-then-returning fiber can never receive a rogue second
resume. Finite timeouts need a task fiber (top-level mains cannot be
cancelled — same upstream limit as `ev/deadline`). `test/suite-thread.ben`
(25 tests, incl. nested fibers) locks the behavior in `make test`. Panics: non-owner
join/alive?, double/concurrent join, join inside `bender_call`.

Pitfalls found (all fixed): `bender_try` around `bender_await` catches the
EVENT suspension itself (sig 13, empty payload) — no try, follow the
channel pattern; worker must gcroot fiber + result across result
marshalling; completion must read `is_error` before freeing its message;
`=` on arrays is identity — tests use `deep=`; `unmarshal_one_fiber`
must init `native_stack{,_base,_size}` explicitly (dirty slots, not
zeroes — wild-stack prime); `bender_slab_page_for` must gate the
mask+magic probe behind live-page membership (wild read on malloc-large
and foreign pointers — per-VM sorted directory now).

Closed (was: live-fiber arguments race): the crash was uninitialized
`native_stack{,_base,_size}` on unmarshalled fibers meeting dirty slots,
fixed by explicit init like `fiber_alloc`. Top-level fiber args are
covered by `test/suite-thread.ben`, and fibers nested inside args and
results round-trip too (probed both directions, 20/20 stable).

## Phase 4 — AOT compiler

Pipeline: parse via `src/core/parse.c`, macroexpand as today, then a
whole-program type analysis and C codegen (`value`/`Bender` for boxed values,
unboxed C for inferred numeric/struct cases). `eval` and code that defeats
inference falls back to the interpreter inside the same runtime.

### Phase 4 step 1 — registration (DONE)

`tools/callgraph.ben` (gated by `test/suite-callgraph.ben`, 66 tests):
whole-file `(do ...)` compile, `disasm` walk, `def`/`contains`/`calls`/
`extern`/`ambiguous`/`unknown`/`dynamic` edges plus stats, with a
reachability + caller/recursive/taint fixpoint on top. Shallow
resolution only (symbolmap ranges + nearest-writer scan); the fixpoint
comes next. Notable semantics, both verified against upstream: a unit
with cross-form forward references fails exactly like real loading
(one honest `uncompiled` line), and statically-unreferenced top-level
defns are dropped by dead-store elimination — the graph is the
statically-live code by construction.

## Non-goals of Phase 1

- No change to the buffer/frame representation (`fiber->data`).
- No thread scheduler yet (single-threaded VM semantics unchanged).
- No collector replacement yet (still the list-of-blocks sweep).
- Semantics of signals, `BENDER_FIBER_MASK_*`, debug stack traces and ev
  fiber scheduling stay identical.

## Addendum — where the later work lives (2026-10-07)

This document stays scoped to Phases 0–4 step 1 mechanics. Everything
after it is recorded in its own notes file:

- Messaging layer API + examples + decision guide (mailbox, pool,
  monitors/links/trap-exit, pids, registry, shared blobs, interrupt,
  timeslice): `docs/internals/messaging-guide.md`.
- AOT pipeline reference (hint surface, widths, arrays, int policy,
  externs, hybrid binaries, harness/parity, divergences, CLI):
  `docs/internals/aot-notes.md`.
- Shareable-values GC review + per-proof outcomes:
  `docs/internals/shared-structs-design.md`.
- Roadmap status for every step (M1–M5, Phase 4 steps 1–13, M4b
  slices): `docs/internals/aot-plan.md`.
- Runtime additions since this doc: `ev/monitor` + `ev/demonitor`
  (handle monitor lists), `ev/register`/`whereis`/`unregister`
  (process-global marshaled-copy registry), `core/shared` blobs,
  `ev/interrupt` (per-fiber resume-boundary delivery),
  `ev/timeslice` (quantum driver: per-resume poll budgets +
  scheduler re-queue); fiber fields `interrupt_requested` /
  `interrupt_value`, VM fields `quantum` / `quantum_remaining`.

## Addendum — grow-on-fault native stacks (Phase D slice 1, 2026-10-09)

Reserve stays 2 MiB + 64 KiB guard per fiber, but only the top 64 KiB
commits at spawn (`BENDER_FIBER_STACK_INIT_BYTES`); guard faults extend
the committed window downward in 64 KiB steps to the faulting chunk
(`BENDER_FIBER_STACK_GROW_BYTES`), so large single-frame jumps cannot
skip growth. New fiber field `native_stack_committed` (lowest
committed address); usable start is fixed so no context re-prime is
ever needed, and both switchers (asm + ucontext) are transparent.
`BENDER_FIBER_STACK_BYTES` is now the cap, not the commit.

Mechanics (`src/core/fiber.c`): a `SIGSEGV`/`SIGBUS` handler (macOS
delivers below-mapping faults as SIGBUS) commits and resumes; the
faulting thread's running fiber (`bender_vm.fiber`) identifies the
mapping — no global registry, no locks, no allocation in the handler.
Anything else chains to the previous action (ASan, user
`os/sigaction` handlers — installing yours later replaces growth).
A red-zone fault prints `fiber native stack overflow` and dies via
the old action (catchable errors are the D3 follow-up). Per-thread
256 KiB alternate stacks install from `bender_init`; `pthread_atfork`
reinstalls in forked children (macOS resets the alt stack to
`SS_DISABLE` across fork — without that, fault handling in children
crashes). Windows stays flat malloc; `BENDER_NO_GROWSTACK` restores
commit-all. C proofs in `tools/fiber-c-test.c` (`make fibertest`):
idle commits exactly 64 KiB, 750 KiB C recursion completes across
growths, 1000 idle fibers commit 65536000 bytes total (vs ~2 GiB
flat), over-cap dies identified by signal. Deep `marshal` still ends
in the depth guard (`MARSH_STACKCHECK`), now reached after
transparent growth — same clean error as before. Under ASan the
handler chains cleanly (growth + overflow all pass); ASan prints one
benign custom-stack warning (`__asan_handle_no_return` ignored — the
shadow cannot see hand-rolled stacks, same as before). Alternate
stacks are skipped under ASan (`__SANITIZE_ADDRESS__`): its allocator
CHECK-fails deallocating around them, and ASan prints its own fault
reports anyway (only the identified-overflow message may be lost
there).

## Addendum — catchable stack overflow (Phase D3, 2026-10-09)

Red-zone faults arm `fiber->stack_overflowed` and commit emergency
space progressively (bounded by the mapping base); below the base it
dies identified as before. The flag converts to a catchable
`"fiber native stack overflow"` error at the next call-path poll
(`JOP_CALL`/`JOP_TAILCALL`/`JOP_RESUME` via `vm_maybe_overflow`,
`bender_call` entry, resume funnel) — check-and-clear, then an ordinary
panic, so `protect`/`try` and the trampoline handle it like any
runtime error. Only call paths check: C depth grows solely through
nesting, and pure-C unbounded descent still dies identified (it never
polls — honest boundary, documented). `fiber_reset` on unwound fibers
clears stale flags and reclaims consumed red-zone space (suspended
fibers keep theirs: parked positions may point into it). C proofs in
`tools/fiber-c-test.c`: red touch raises with its message, fiber
errors, repeat overflows catch again, reset reclaims. Plain Bender
code cannot trigger it (depth guards trip first); it exists for
FFI-callback recursion, resume chains, and future AOT code.

## Addendum — hard guard below the red zone (AI-authored)

Each mapping is now `[hard guard 64 KiB][red zone 64 KiB][usable 2 MiB]`
(`BENDER_FIBER_HARD_GUARD_BYTES`, `src/core/fiber.c`). A red-zone entry
commits at most down to the hard guard, which the fault handler never
commits, so it is `PROT_NONE` for the mapping's whole life. Before this,
the red zone was the lowest part of the mapping and one touch committed
all of it to the base, leaving no unmapped page below the stack; when the
kernel had placed any writable mapping directly below (for example another
fiber stack's committed top), an over-cap descent ran on silently into that
neighbor instead of faulting.
That was the intermittent `FAIL: over-cap recursion dies by signal` /
`over-cap death names the stack` in `make fibertest` (about 1 run in 20,
more under load or with a different address layout). `tools/fiber-c-test.c`
now also asserts, deterministically, that the mapping base stays
unreadable after a red-zone commit.
