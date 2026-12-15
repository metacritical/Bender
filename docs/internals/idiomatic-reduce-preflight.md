# I2 preflight: boot `reduce` after a VM callback

AI-authored diagnostic and VM oracle, based on `f36d52df0`. **Decision:
keep this fold boxed.** The original VM return route is confirmed, but a
standalone native iterator region would pay a transition after every callback
for at most four displaced VM opcodes. The current entry-cost model and a
historical short-region regression argue against enabling that region. This
is a decision about the existing Tier-B route, not a measured speed result
for a new executor.

## Reproduce the VM oracle

From the repository root, point `BENDER` at an existing binary:

```sh
BENDER=/private/tmp/bender-c2-i1/build/bender
export BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_NUM_THREADS=1 BENDER_JIT=off
"$BENDER" --no-jit test/suite-idiomatic-reduce.ben </dev/null
BENDER_QUANTUM_REFILL=0 BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
  "$BENDER" --no-jit test/suite-idiomatic-reduce.ben </dev/null
```

Both runs passed 22/22 assertions with the supplied binary, which reports
`1.43.0-dev-d8c857ac1`. No rebuild was used. The second run is a settings
control; it does not prove a collection or a quantum expiry fired. The
[suite](../../test/suite-idiomatic-reduce.ben) checks left-fold order,
nil/false elements and accumulators, live array replacement and growth,
throw propagation and effect cutoff, yield/resume with outside mutation
and shrink, empty folds, and lexical shadows of both `range` and `reduce`.
Its assertions do not depend on bytecode PCs.

## Original bytecode and live VM return

```sh
"$BENDER" --no-jit -e '
  (let [code ((disasm reduce) :bytecode)]
    (eachp [pc op] code (print pc " " (string/format "%q" op))))'
```

```text
0 (movn 3 1)
1 (ldn 4)
2 (next 5 2 4)
3 (jmpni 5 6)
4 (in 4 2 5)
5 (push2 3 4)
6 (call 3 0)
7 (next 5 2 5)
8 (jmp -5)
9 (ret 3)
```

The six boxed slots hold `f`, `init`, `x`, `acc`, the temporary element
(initially nil) and the cursor. `jmpni` exits on a nil cursor; the backedge
targets PC 3. The `CALL` writes its return value to `acc`. This is the actual
fixed-arity boot definition ([`reduce`](../../src/boot/boot.ben#L1200-L1216)
and [`each-template`](../../src/boot/boot.ben#L634-L648)); the observed PCs
apply to these words and must be rediscovered for another binary.

This debugger-only witness finds the callback's successor from the live
disassembly. It observes the real caller frame by function identity and
compares the accumulator before and after the callback return:

```sh
"$BENDER" --no-jit -e '
(def code ((disasm reduce) :bytecode))
(def call-pc (find-index (fn [ins] (= (quote call) (ins 0))) code))
(def return-pc (inc call-pc))
(def acc-slot ((code call-pc) 1))
(defn show-fold [label worker]
  (let [fr (find (fn [f] (= reduce (f :function))) (debug/stack worker))]
    (printf "%s status=%q pc=%d acc=%q"
            label (fiber/status worker) (fr :pc) ((fr :slots) acc-slot))))
(def worker (fiber/new
             (fn [] (reduce (fn [acc x] (+ acc x (if (= x 1) (yield :parked) 0)))
                            0 (range 1 3)))
             :yd))
(printf "first=%q" (resume worker))
(show-fold "parked" worker)
(debug/fbreak reduce return-pc)
(resume worker 10)
(show-fold "after callback" worker)
(debug/unfbreak reduce return-pc)
(printf "result=%q" (resume worker))
' </dev/null
```

```text
first=:parked
parked status=:pending pc=6 acc=0
after callback status=:debug pc=7 acc=11
result=13
```

This establishes a **VM** arrival at the original return PC with the result
already stored. It does not establish native entry; the breakpoint modifies
the live word and deliberately exercises the VM/debug path.

## Native capability gaps and validation

- **Discovery and attachment.** I1's spectral-norm row sums and Nsieve's
  prime-count fold call boot `reduce`; OpenSimplex's inner fold does too.
  The retained builds report `extern reduce`, so those compiler runs never
  selected its loop. The unit walk can recognize the core binding without
  registering its definition, and S1 does not propagate a useful callback
  target through that external fold
  ([walk](../../tools/callgraph-walk.ben#L175-L235),
  [S1](../../tools/sa-cfa.ben#L276-L342)).
  Tier A refuses backedges that require VM quantum polls
  ([admission](../../tools/callgraph-native-lib.ben#L119-L139)).
  A future isolated test would need a single descriptor for the actual boot
  function, bound to vetted live words, flags, fixed arity, slots and
  constants, with normal epoch revalidation. Emission, registry publication,
  and attachment to that exact live definition are separate observations.
  Names, S1 may-targets, and observed argument classes confer no authority.
- **Original return route.** [`JOP_RETURN`](../../src/core/vm.c#L2561-L2575)
  pops the callback, stores its result in the caller, and runs the GC check.
  [`vm_native_reenter`](../../src/core/vm_native_attach.h#L105-L162) tests
  the mask at the caller's `pc + 1`; revalidation and the trampoline follow.
  To establish live native re-entry in a separately authorized diagnostic,
  mark **only** the decoded callback successor (PC 7 here). On the same
  fiber and boot-function frame, pair a witness after the VM return's GC
  check and result store with a witness at the executor's selected entry,
  before its first native operation. Record the definition, original PC,
  result slot/value, and subsequent original-PC exit, and distinguish
  a live guard hit from an entered executor that immediately refused.
  Match each normal callback return to one entry and each thrown or still
  parked callback to none. Require a mask-bit-off control with the same
  descriptor and zero entries, and a wrong-definition or live-guard miss
  that continues in the VM. Keep breakpoints off for the positive native
  witness. Whole-definition `--work-profile` entry totals can supplement
  those checks but do not identify the entry PC by themselves
  ([existing call-resume fixture](../../test/suite-native-call-resume.sh#L49-L61)).
- **Effect, root and poll guards.** Limit any candidate to a live plain
  array, check the actual cursor tag and integer domain before increment
  (including overflow), and use the current count and backing storage for
  reads. Reload after callbacks, polls that yield, and stack relocation;
  keep boxed state rooted in the real frame. A failed guard returns to the
  unexecuted original instruction, with completed effects and polls intact.
  Retain the PC 8 backedge poll, with interruption at that original PC.
  Non-arrays, lazy or abstract iteration, breakpoint/step, trace, and
  profiling need VM fallback unless their observer behavior is verified.
  `range` stays a real eager call with its existing argument errors, numeric
  order, allocation and identity
  ([implementation](../../src/core/corelib.c#L455-L499)).
- **VM boundaries need explicit ownership.** The stock loop emitter can run
  [`PUSH_2` natively](../../tools/loop-executor.ben#L698-L709), but
  [VM `PUSH_2`](../../src/core/vm.c#L2948-L2959) checks for collection.
  Keep both `PUSH_2` and the callback `CALL` in the VM, including pending
  arguments, overflow, dispatch and real frames. PC 4 `IN` commits the frame
  PC in the VM; exiting native code at PC 5 commits PC 5 instead. If that
  changes the frame seen by a collection observer at the push, keep `IN`
  boxed too. For a route witness, set
  [`BENDER_NATIVE_NO_CONTINUATION=1`](../../src/core/vm.c#L4315):
  a regular Tier-B boundary at `RET` can otherwise be handled by the
  [trampoline's native return pop](../../src/core/vm.c#L645-L674)
  before `JOP_RETURN` gets it
  ([return guards](../../src/core/native_return.c#L38-L54)).

## Transition cost: no-go for the stock route

The longest steady span from the callback successor is `NEXT, JMP, JMPNI,
IN`, ending before `PUSH_2`. The last callback return takes the nil branch
after three native opcodes. For `N > 0` callbacks that all return normally,
a post-return-only region would make `N` entry/exit pairs for at most
`4N - 1` displaced VM opcode executions, or `3N` if `IN` stays boxed.
Those are bytecode counts, not timings. The ordinary VM callback work and
range allocation stay in both arms.

Reproduce the cost-model check without emitting code:

```sh
"$BENDER" --no-jit -e '
(import ./tools/native-entry-admit :as entry)
(import ./tools/loop-executor-plan :as plan)
(def d (disasm reduce))
(def code (d :bytecode))
(def exact-boundaries
  (entry/entry-flags code (fn [pc] (has-value? (quote [push2 call ret]) ((code pc) 0)))))
(pp {:exact-boundaries exact-boundaries
     :worth-with-unresolved-callback (entry/worth d @{} @{} nil nil)
     :region-mask-with-exact-boundaries (plan/region-mask code nil exact-boundaries)})
'
```

Observed: explicit VM boundaries produced ten `false` cost flags. The
stock model with an unresolved callback returned `true` for PCs 0–8,
because unresolved calls are optimistically assumed native for this
heuristic. Even supplying the ten explicit `false` flags produced mask
`0x00000000000003ff`: the
[short-definition mask](../../tools/loop-executor-plan.ben#L135-L157)
marks every PC of a definition of at most 16 words. Thus a stock mask would
not be evidence of profitable admission, and could also enter at boundary
PCs where it has no work.

The [historical entry-cost notes](../../tools/native-entry-admit.ben#L1-L39)
report about 25–35 ns per Tier-B transition on arm64 (roughly 15–20
interpreted dispatches) and an OpenSimplex regression with about five
native opcodes per entry. `NEXT` and `IN` cost more than bare dispatch,
so that comparison is adverse evidence, not a lower bound for this
fold on the current runtime. No paired native cost was measured here.
Reopen only if a matched measurement on the current runtime shows the
actual iterator work can repay the transition without skipping any VM
boundary. In that case, first verify the route above, then require
repeatable retired-instruction wins on both spectral-norm and Nsieve
bench-size idiomatic rows, output parity, and no panel regression. Use
the [I1 runner](idiomatic-gap.md#reproduce) and collect route telemetry
separately from instruction and peak-RSS measurements. Range elision,
pipeline fusion, callback inlining and Goose changes are outside this
preflight.
