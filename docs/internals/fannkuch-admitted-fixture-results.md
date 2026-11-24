# Phase E: admitted Fannkuch fixture feasibility

AI-authored investigation under user direction, from clean tracked HEAD `8576e0e9cc32a3bfbb41e0a85a0e71f59161ce0b`. **NO-GO for a fixture satisfying all requested properties.** The actual Fannkuch caller and callee do generate and execute, contrary to the earlier empty-image attempt, but the existing opt-in known-call selector does not emit a known-call attempt at their PC20. No selector or production code was changed, no continuation prototype was implemented, and no commit was made. A neighboring-PUSH equivalent, such as the existing residual workload, demonstrates a different known-call site but does not establish the intervening-LDU PC20 edge or its incoming-route obligations. This is not a proof that every conceivable equivalent fixture is impossible.

## Reproduction and observed evidence

The AI-generated scratch evidence is at `/tmp/fannkuch-admitted-fixture-1MyrDy1t`; it is temporary, not an installed or permanent test fixture. `SHA256SUMS` lists source, exact generated word arrays, generated native C, descriptor and continuation lists, generated image C, binary, compiler, runtime archive, output and work-profile hashes. The retained scratch checkout was constructed by `git archive HEAD`, then `make -j4 NATIVE_EXECUTORS=1`. From that checkout:

```sh
env BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_KNOWN_CALL=1 \
 BENDER_NATIVE_PRIVATE_CALLS=0 BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 \
 BENDER_EXECUTOR_LEAF_MIN_CALLS=0 \
 build/bender --aot bench/benchmarksgame/fannkuch.ben --native -o "$root/enabled"
env BENDER_NO_PROFILE=1 "$root/enabled" --work-profile "$root/enabled-work.json" 7
```

`enabled-native/native-executors.txt` contains `1 count-flips` and `2 fannkuch-core`; `native-continuations.txt` is empty. `native.c` contains `nx_1_code` and `nx_2_code`, and `native_init` publishes both via `bender_native_registry_add`. Startup reports `native_init: available 2 frame executors`. The work profile reports `count-flips` 6,119 entries and `fannkuch-core` 19,127 entries, with 1,100,134 native ops, 5,044 interpreted calls and **zero chained calls**. Counters show executor activity, not individual CALL-site admissions or isolation. Exact stdout (including final newline):

```text
228
Pfannkuchen(7) = 16
```

The generated caller word array is in `words.txt`; at PC18–20 its words are `562, 2861, 723509`, representing PUSH2, LDU and CALL. Generated labels load two pending arguments, load the live upvalue into slot 11, and invoke the ordinary call ladder with result slot 10, returning to VM on ordinary function fallback. The generated file has **no** `bender_native_known_call_enter` invocation. `tools/native-known-call.ben:count` demands an immediately preceding original PUSH/PUSH2/PUSH3 and scans branch targets against CALL. LDU immediately before PC20 means no static certificate or emitted known gate. Retargeting to PC18 is not a safe equivalent: entries bypassing PUSH or LDU require separately proved control flow. Do not widen the selector to manufacture success.

The first scratch build used the existing checkout's non-native-enabled runtime, even though generation emitted descriptors: it reported registrations refused, and zero work counters. It is an invalid positive control, retained only to document the configuration trap. The successful run above rebuilt the runtime with `NATIVE_EXECUTORS=1` in the isolated scratch checkout.

Selected SHA-256 values:

| Artifact | SHA-256 |
|---|---|
| source.ben | `eb1ba508dec95f6fdba7f3db3d7460472f11a8bb22396fe5fa612189129c06ab` |
| words.txt | `619d9ce4a182b0c9096b816207065c8fedebe9fc044049617b39be3ad23a93b5` |
| enabled-native/native.c | `d3f1a1972cbf530b25a9e3e8d5c28dcd0e66c43a48d8c14dfe1f5629395b7c0e` |
| enabled binary | `597b0f6e24885ca4ac74cdeb739ffb96f839a95aee70d02f0d1c2bee610cffcd` |
| output | `2dc0a3cd4a547ba69389f97f3b447bd4d487fe6216c3cacd2f9bf8c908dc127f` |
| enabled work profile | `2fb35822c815aaf170fbd020d56586c5935dd467347b767e3025f16a91f88498` |

## Incoming-route audit and limits

The generated descriptor functions `nx_1` and `nx_2` and descriptors are local symbols in the linked image (`nm`); publication and explicit registration switch are in generated C. Source audit identifies VM dispatch/resume through `vm_native` including attached and lazy-attach paths, its trampoline indirect `d->native_code->execute`, trampoline re-entry after call/return and GC, and private dispatch's `s->execute`. The known-call helper can route through ordinary or captured call-enter and caches registry uniqueness; it is absent from this generated file. Generated CALL also includes predicate, alias, cfunction and container fast paths before VM fallback. The runtime binary contains private dispatch symbols even though the explicit generator setting disables private calls. Descriptor local linkage does not establish exhaustive pointer provenance or rule out every indirect caller. No final-image relocation/disassembly target resolution, direct-bypass mutant, writer freeze, PC witness, one-way interpreter latch, registry uniqueness probe or per-entry authorization was implemented. This is a preliminary route inventory, **not** the linked-image closure audit required by `fannkuch-call-writer-freeze-design.md`.

These observations neither establish the requested known-call machinery exercised nor meet the closed-universe gates. Existing unrelated adjacent-PUSH tests and the historical unsafe scratch selector experiment are not substitutes. Further work requires either a genuinely admitted equivalent with an independently justified relationship to the PC20 question, or a separately reviewed selector design; in both cases actual gate counters and the specified exhaustive linked-route and writer controls remain mandatory before any continuation experiment.
