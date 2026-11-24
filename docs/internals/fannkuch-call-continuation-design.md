# Phase E: fannkuch native call continuation

AI-authored investigation under user direction; design only, no production edits. Baseline HEAD `f5c784c9f56397c1ec41d2daaaf2269b7dc99c9e` was clean at start. Work counters are not time or retired CPU instructions. A separate concurrently authored untracked document appeared during the investigation and was not touched.

## Reproduction

On this host, from the repository root:

```sh
make -B -j4 NATIVE_EXECUTORS=1
BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" build/bender \
  --aot bench/benchmarksgame/fannkuch.ben --native -o /tmp/fannkuch-e-native
BENDER_NO_PROFILE=1 /usr/bin/time -p /tmp/fannkuch-e-native \
  --work-profile /tmp/fannkuch-e-work.json 10 > /tmp/fannkuch-e-out
BENDER_NO_PROFILE=1 /tmp/fannkuch-e-native \
  --work-profile /tmp/fannkuch-e-work2.json 10 > /tmp/fannkuch-e-out2
BENDER_NO_PROFILE=1 /tmp/fannkuch-e-native 10 > /tmp/fannkuch-e-plain.out
cmp /tmp/fannkuch-e-work.json /tmp/fannkuch-e-work2.json
cmp /tmp/fannkuch-e-out /tmp/fannkuch-e-out2
cmp /tmp/fannkuch-e-out /tmp/fannkuch-e-plain.out
```

All comparisons passed. The exact stdout, including final newline, SHA-256 `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8`:

```text
73196
Pfannkuchen(10) = 38
```

The instrumented run took 3.64 s wall, a single observation, not a speed estimate. The compiler must be rebuilt and emission must set `BENDER_NATIVE_EXECUTORS=1`; an initial image built without this setting had zero executors and all-zero work counters and is not the baseline. Profile JSON SHA-256 `73a1bc275c0607696298ae8e1fd07bad8f84117fb19c137bd6e0f60457cb464f`:

| work counter | baseline |
|---|---:|
| interpreted dispatches / calls | 15,225,862 / 3,628,804 |
| native operations / entries | 1,229,541,492 / 18,857,227 |
| total VM exits / generated native boundary exits | 13,492,902 / 3,628,801 |
| chained calls | 0 |
| count-flips entries / ops / boundary exits | 5,108,732 / 968,341,407 / 3,628,800 |
| fannkuch-core entries / ops / boundary exits | 13,748,495 / 261,200,085 / 1 |

GC counters are advisory: 7,725 allocations, 177,235,270 barrier calls, zero collections. Do not infer production GC safety from this run. There are 10! = 3,628,800 source-level count-flips calls. Entries exceed calls because polling and VM re-entry split executions. Generated boundary counts do not count every executor exit: ordinary call fallback uses `NX_EXIT`, whereas `NX_BOUNDARY` increments the boundary counter. Consequently those 3,628,800 count-flips boundaries are its **return PC 26**, not caller call exits; native return handling may consume that boundary without entering the interpreter.

## Artifact and candidate

`/tmp/fannkuch-e-native-native/native.c`: core PC 18 pushes two slots (`q`, `perm1`), PC 19 loads the live closure environment into slot 11, PC 20 is ordinary CALL to slot 11, result slot 10, PC 21 resumes. `count-flips` ends at PC 26 with `NX_BOUNDARY(26)`. The runtime uses the actual closure value: no hardcoded callee identity or benchmark-specific fusion is valid. The existing opt-in `BENDER_NATIVE_KNOWN_CALL=1` selector (`tools/native-known-call.ben`) requires PUSH immediately before CALL and emits nothing for this PUSH2/LDU/CALL shape. Confirmed with a separate opt-in image: same deterministic work vector and zero chains.

The narrow reusable candidate is a **verified** exact straight-line PUSH2; LDU; CALL edge with no control-flow entry at LDU or CALL bypassing PUSH, no stack-affecting intermediate instruction, and a live runtime argument-count check. Infer nothing from the source name or hint. It may call the existing `bender_native_known_call_enter` on the live loaded value, which checks the current caller/callee, descriptor, arity, registry generation, bytecode and validation epoch. Refusal must retain the existing call ladder and original state. Static proof must include all branch targets and every possible entry mechanism, not just an adjacent-instruction pattern. Do not enable the special captured-*callee* route just because the caller itself has an environment: the runtime's ordinary noncaptured-callee gate remains authoritative.

## Scratch-only work probe, not a safe implementation

Copied `tools` to `/tmp/fannkuch-e-tools` and changed only the scratch selector's previous-instruction lookup to skip an immediately preceding LDU when deriving the PUSH arity. It did **not** add the required branch-to-LDU proof, so it is not safe to ship or evidence of semantic correctness. The build tools expected a sibling `build`, so `/tmp/fannkuch-e/build` was symlinked to this checkout's build. Commands:

```sh
mkdir -p /tmp/fannkuch-e-tools /tmp/fannkuch-e
cp -R tools/. /tmp/fannkuch-e-tools/
# Scratch edit: native-known-call.ben chooses pc-2 instead of pc-1
# when pc-1 is LDU; selector is intentionally incomplete.
ln -s "$PWD/build" /tmp/fannkuch-e/build
BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_KNOWN_CALL=1 \
 BENDER_TOOLS=/tmp/fannkuch-e-tools build/bender --aot \
 bench/benchmarksgame/fannkuch.ben --native -o /tmp/fannkuch-e-scratch
BENDER_NO_PROFILE=1 /tmp/fannkuch-e-scratch \
 --work-profile /tmp/fannkuch-e-scratch.json 10 > /tmp/fannkuch-e-scratch.out
cmp /tmp/fannkuch-e-out /tmp/fannkuch-e-scratch.out
```

Scratch selector SHA-256 `2006c6b04214ec2743f30c4b3c412c668c4691966a0093eabd4477bd7e9b67bb`; generated C confirms a known-call attempt at PC 20. Stdout matches exactly. In this one input, interpreted calls fell 3,628,804 → 18,402, interpreted dispatches 15,225,862 → 11,597,062, total VM exits 13,492,902 → 9,864,102. Chained calls were 3,610,402; native ops, native entries and native boundary counter were unchanged. The 18,398 difference between source-level calls and reported chains is not separately attributed; do not assert all are failed admissions, and do not treat counter deltas as timing. A theoretical upper bound is 3,628,800 caller call dispatches, not the entire 13,492,902 VM exits and not an estimated speedup. Return boundaries stay counted even when handled by trampoline. Scratch JSON SHA-256 `2ce69ad951dd41f0b478173eabe640880aab5efb4b5b8b3c802a2831000b9ac1`.

A short unprofiled alternating sequence baseline/scratch/scratch/baseline/baseline/scratch yielded baseline wall 3.15, 3.14, 3.12 s; scratch 3.13, 3.11, 3.16 s, using `/usr/bin/time -p` and `BENDER_NO_PROFILE=1`. Medians 3.14 vs 3.13 s; quantization, load, tiny sample and the unsafe selector preclude a speed claim. It establishes no useful measured elapsed-time ceiling and does not justify shipping. Work savings can be offset by checks, trampoline and layout.

## Correctness contract before any implementation

* **PC and stack:** Before commitment, all refusals retain arguments and CALL PC so VM executes once. At successful call, install caller PC = CALL, create the genuine callee frame and enter at PC 0. Resume caller at CALL+1 and decoded destination only after return. Return must retain CALL through the GC seam; do not cache stack pointers over `bender_fiber_funcframe`, GC, or callbacks. Stack growth, maxstack, overflow, arity and error frames belong to existing VM paths on refusal.
* **Polling and control:** Preserve exactly the CALL poll, and all callee/backedge polls; an interrupt before commitment leaves the original PC and state for re-execution. Keep trampoline's bounded chain budget and resume checks. Exercise quantum edges and repeated suspend/resume, including interrupt exactly at CALL and within callee.
* **Redefinition and provenance:** Load the actual env value at each call; never freeze a function pointer across calls. Trace/profile/breakpoint modes fall back. Preserve registry uniqueness and generation, descriptor identity and epoch revalidation at admission and after GC. Test rebinding, descriptor replacement/invalidation and the fallback path.
* **Errors, GC and fibers:** Keep true frames and VM error/trace semantics; support no calls that bypass hooks. Existing `native_call_enter_impl` performs the call GC check after publishing the frame, and trampoline return uses deferred pop and the return collection seam. Preserve rooted fiber/closure/arguments/return values, fiber transitions, signal, finalizer, collection and error behavior, and reacquire moved pointers. Test heap arguments/results, forced collection at both seams, stack growth, debugger/profile, trace, unexpected callable/arity, exception and nested fiber behavior; audit capture and frame lifetimes independently.
* Differential tests must include all branch and alternate entry paths into the three instructions, stale/unexpected stack, a changed callee, exact output/PC/trace comparisons, randomized poll budgets, forced GC and overflow. Run full native and interpreter suites and independent strong-tier review. An instruction-adjacency-only proof such as the scratch selector is insufficient.

## Decision

**GO for a narrowly scoped, independently reviewed proof-and-test investigation; NO-GO for production enablement now.** Dynamic caller dispatch work is substantial, but this scratch probe shows no convincing time gain and is intentionally unsafe. Do not merge the scratch modification or infer a performance win from the counters. A later candidate must use a sound control-flow proof, pass the complete semantic matrix, and show a replicated, isolated benefit without unacceptable regressions.
