# Capability 1e workload identification — read-only evidence

AI-authored inventory under user direction. **No build, emission, executable launch or timing was performed for this task.** Evidence comes from existing source, sealed generated C/manifests and previously recorded attribution. Prior results are not a prediction for Capability1. The first-study/frozen poll cohorts remain unchanged.

## Recommendation

Use **`test/fixtures/native-call-residual.ben` → `residual-direct` calling `residual-add`** as the primary unrelated measurement workload. It already satisfies the caller/plain-call/hot-count shape, and its old public control demonstrably interprets exactly the call we intend to remove. Use `residual-light`/`residual-rich` as optional dependent/nested-call corroboration, not by subtraction as the same treatment. Keep private-call mode **disabled** in the new comparison; arrange ordinary registered leaf executors through the existing PGO leaf path or explicit normal registration.

For a Mandelbrot-adjacent number, a **separately declared new fixed-arity checksum caller** around the unchanged registered `mandel-iter` can qualify structurally, subject to decoded call/plain-arity/descriptor checks and capture-lift approval. The existing checksum driver is still vararg and does **not** already qualify. Neither option changes or directly measures the full-PBM `main` number.

## 1. Primary preexisting candidate: residual-direct

Source `test/fixtures/native-call-residual.ben:38–46`:

- Caller `[leaf a b n]`, exact arity4, loop-carried i/total, original arithmetic before and after its call.
- Each iteration computes x=a+i, then `(leaf (+ x 1) b)`, adds result+2+i, increments i.
- Actual callee argument is supplied by harness as `residual-add [a b]` (source line2), exact arity2. Call target is runtime-provided, not statically named; new selection must match the live registered callee descriptor and reject replacement.

**Sealed generated evidence:** `/tmp/bender-residual-l8CrKlLa/seal-build/generated/native.c`, source and generated hashes retained by `docs/internals/native-call-residual-evidence/manifest.json`.

| Item | Existing emitted evidence |
| --- | --- |
| Ordinary caller executor | `nx_6_code`,14words,11slots,arity/min/max4/4/4; definition at generated C line1251 |
| Arguments | PC6 `PUSH_2`: writes original s8 and s2 into fiber argument stack, capacity/maxstack checks retained |
| Target call | PC7 plain `JOP_CALL` word2357 (`0x935`:opcode0x35), callee s0, result s9; generated C lines1154–1207 contains live `nxargc=stacktop-stackstart` |
| No selected continuation | Archive `native-continuations.txt` is empty; ordinary call ladder ultimately `NX_EXIT(7,BENDER_NATIVE_VM)` |
| Registered callee | `nx_1_code`,2words,3slots,arity2/2/2, exact add then return; `native-executors.txt` lists residual-add through residual-direct |
| Actual attachment/coverage | `.../attribution/direct-public.stdout`: attached_mask33 = add+direct, registry_count6, private_enabled0 |
| Actual hot interpreted calls | 131,072 for n4096 x32 retained-work repetitions; native_continuations0, native_returns131,072, VM dispatches131,104 |

This resolves the key ambiguity: **a native caller can and does exit at its call site**. Presence of that exit is the opportunity, not evidence that the caller lacks an executor. Boxed native return already occurs in the public control; new route targets call dispatch/transition, so do not claim to newly eliminate all call+return costs.

Existing independent oracle in `test/native-call-residual.c:63–74`: direct/light result `n*n + 4.75*n` using exact dyadic values; harness supplies a2.25,b0.5,n4096 and repeats32. The recorded profile has enough dynamic calls to matter, but baseline elapsed is only milliseconds: a new timing protocol may require preregistered repetitions/outer measurement design to control noise, not retuning after results. Existing harness has an internal timer and private-ABI requirements; use its source/oracle as reference, **not uncritically reuse private-vs-public binary/mode comparison** for a new capability.

### Critical leaf-registration caveat

The sealed producer enabled `BENDER_NATIVE_PRIVATE_CALLS=1`, which selected private-eligible tiny add/mul/edge definitions as public descriptors too. New capability must not depend on enabling that private ABI merely to make its demonstration work. Ordinary loop callers remain eligible automatically, but profile-free ordinary **straight-line leaf** emission is PGO-gated (`tools/callgraph-executors.ben:96–109,125–129`). Therefore before 1e:

1. Use existing compatible PGO call evidence + explicit `BENDER_EXECUTOR_LEAF_MIN_CALLS` to emit add/edge normal descriptors, or test harness explicit normal `bender_native_register` with original source-derived descriptor; report the choice.
2. Turn private mode/producer off for both measured arms; verify emitted and actual attached target IDs rather than assuming archived IDs are stable.
3. Freeze identical profile/selection/runtime in control/treatment. Prove baseline has no existing selected successful outer continuation; otherwise the new contrast is only duplicate authorization/overhead.

No new compile was done to claim current no-private leaf selection is already verified.

## 2. Additional existing residual callers

All are actual normal loop descriptors in the same archive:

| Caller | Fixed arity | Plain hot call PCs | Callee | Dynamic source-level count at4096x32 |
| --- | ---: | --- | --- | ---: |
| residual-light / nx4 | 5 | PC6 after PUSH3PC5 | residual-edge,arity3 |131,072 outer calls |
| residual-rich / nx5 | 6 | PC13 and PC26 | residual-edge,arity3 |262,144 outer calls |
| residual-direct / nx6 | 4 | PC7 after PUSH2PC6 | residual-add,arity2 |131,072 outer calls |

`native-call-residual-results.md:19` explicitly records six public descriptors, native outer regions, **no selected outer continuations**, and exits at ordinary call sites. Separate public attribution light/rich reports interpreted calls131,072/262,144, but also native_continuations131,072/262,144 from their inner edge/private-compatible infrastructure. That makes **direct cleaner for the first contrast**. Light/rich introduce dependent packets and an additional call level; they cannot be subtracted to isolate a pure boundary instruction cost.

## 3. Existing continuation fixtures: secondary correctness, not narrow fixed-arity measurement

`test/fixtures/native-continuation-chain.ben` deliberately gives most callers/callees optional tails to disambiguate structural attachment and test nil-fill. `chain1` is fixedarity1 but calls `chain2 [x &opt k]`; `chain2` calls fixedarity `chain3` but is itself optional. Side/panic/deep/alloc cases similarly use optional signatures, side effects or recursion. Those are valuable existing semantic regression gates but **do not meet the initial exact fixed-arity-both-ends measurement scope unchanged**. Do not quietly broaden scope to manufacture a candidate.

## 4. Num-kernel driver: does not currently qualify

`bench/cross-runtime/num-kernel.ben` has an eligible loop callee `mandel-iter [cr ci]`, but the grid/accumulator driver is **top-level thunk**, not an existing fixed-arity loop function. Archived ordinary native manifest `/tmp/pc0-cohort-wh_tns69/num-kernel/control/image-native/native-executors.txt` lists only `1 mandel-iter`. Its call currently has no eligible native caller. Creating a fixed-arity caller would be a new driver, not evidence of preexisting caller activation; no claim that Capability1 alone changes this existing full driver.

## 5. Fixed-arity Mandelbrot checksum caller: conditional structural yes

Existing `docs/internals/mandel-residency-kernel.ben:17` uses `(defn main [&] ...)`, parses dynamic args and prints. It is vararg and ineligible exactly like full-PBM main; replacing only the callee route cannot accelerate its outer JOP_CALL.

A proposed **new driver wrapper**, clearly labeled new rather than preexisting, may factor the same y/x grid and checksum into a separate ordinary `(defn checksum [n] ...)` with fixedarity1. Keep CLI parsing/printing/os-exit outside it. It need not change coordinate arithmetic, y/x/call order, MAX-ITER capture or checksum. Division/calls are admitted *boundaries* in existing loop executors, so a fixedarity no-nested-definition checksum loop can have native regions despite exiting for divisions; it is not automatically disqualified by those operations. The intended `(mandel-iter cr ci)` has two args and should be a plain call (one-argument superops cannot represent it).

However, structural eligibility and profitable activation are distinct:

- Must inspect actual disassembly for no VARARG/STRUCTARG/NEEDSENV/namedargs/nested defs, supported opcode list, exact pending two-argument stack and nonterminal plain call.
- Callee registered executor must be uniquely attached; capturing `MAX-ITER` remains a live actual-closure environment, so Capability1's capture lift must pass Luna's review and GC/epoch tests. Without it, this candidate is explicitly unavailable.
- Caller may capture its callee function, which existing ordinary emitter can read with LDU if it does not expose its own locals. Do not replace real closure or hoist captured values.
- Division boundaries may cause native entry/exit per coordinate; runtime gating/counters and code layout can offset any call-dispatch gain. No predicted speedup from call count.
- At N1600 this driver makes2,560,000 callee calls by grid definition, but that is a **proposed expected count**, not newly measured native activation. Separate hooks must prove successful known-call transitions before timing.

This would supply a valid **Mandelbrot-adjacent fixedarity caller experiment**, not full-PBM carry-through or a preexisting-independent benchmark. Preserve prior frozen checksum source/results unchanged; use a new named artifact and same input/output oracle.

## Decision for 1c/1e

1. Primary implementation/performance validation: **existing residual-direct→residual-add**, with normal leaf registration policy explicitly fixed and private route off.
2. Optional richer validation: existing residual-light/rich, acknowledging extra already-native inner transitions.
3. Capture-capability validation and adjacent high-call-count number: separately declared fixedarity checksum caller only after capture-lift review, never relabel existing vararg driver as eligible.
4. Existing num-kernel top-level driver and optional continuation fixtures are not qualifying primary fixedarity caller measurements unchanged.

No builds/timings are authorized or performed by this identification task. Parent/Luna review and explicit implementation gate remain prerequisites.
