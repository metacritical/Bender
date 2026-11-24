# Frozen-source follow-up: retained guarded array reads

AI-authored independent review under user direction. This follow-up supersedes the earlier **NO-GO** below, whose evidence had concurrent input changes. **Bounded GO** to retain the current default-on generated array-read semantics for the reviewed source and tested configurations; no defect found. This is not a universal platform, full-runtime, or performance certification. No runtime, emitter, or test source was edited for this review.

## Exact-source reasoning

At `tools/loop-executor-call.ben:32`, only the exact string `0` disables emission; unset and all other values enable it. The generator tests the live boxed receiver is ARRAY, arity exactly one, key `bender_checkint`, and an unsigned index below live count; valid array count is nonnegative, so this excludes negative and out-of-range indices. The direct element copy matches `bender_native_container_call_fast` and `bender_in`; all mismatches fall through the original helper/VM so existing errors and hooks remain. Callee and fused key are captured before destination assignment; ordinary pending argument remains available. Each access reloads the live object, count and data; no backing pointer is retained. The pure load precedes `bender_native_poll`, which only tests suspend/quantum and cannot collect or invoke user callbacks. A poll failure exits at original PC before committing the result or consuming arguments; success stores the boxed result and resets pending stack, matching the existing helper. This depends on valid array/frame invariants and supported VM mutation rules. It does not re-prove unrelated call optimizations.

Rollback: set `BENDER_NATIVE_ARRAY_READ=0` **when emitting**, then regenerate and rebuild every affected native artifact. An environment change alone cannot alter previously generated binaries; this is not a runtime kill switch. Other values, including an empty string, do not disable it.

## Frozen focused checks

Unique scratch `/tmp/array-final-zI7VW7io` (ephemeral), distinct cache paths. Hashed inputs below and build tools were unchanged in before/after `shasum -a 256 -c` checks; superops fixture/harness were separately hashed before their tests and verified afterward. This proves stability of the enumerated files, not every transitive input. Pre-existing `build/bender` and amalgamation were used, not freshly rebuilt or independently attested as matching all current source. Emitter scripts and generated C used the frozen working-tree inputs; C harnesses compiled against the frozen amalgamation. Logs and artifacts are in scratch.

* Alias script PASS: assembled CALL_1 destination/receiver/key alias and refusal tests; three direct guard sites checked.
* Artifact PASS: existing script off/on/off with same output/cache; additional on/off/on used same output/cache, compared the two on artifacts and all run outputs. Eight sites stripped exactly from on to off by shape gate. Fresh process unset equals explicit on generated C, and repeat explicit on is byte-identical.
* Focused call-ladder differential PASS for explicit off and on, each default, quantum 1, quantum 2, and `BENDER_NO_NANBOX` quantum 2. It checks live array values including boxed heap elements, mutation/growth, invalid/empty/out-of-range keys, wrong arity and interrupt behavior. The NONNANBOX harness uses a separately compiled amalgamation; generated source was shared across representations.
* Only relevant native-diff superops fixture, not broad matrix: off/on each default and quantum 2 PASS; fused calli/call1 indexed arrays, error fallback, and generation 1/2 interrupt parity included. This is not a full native-diff matrix pass. No broad long matrix or new performance run was undertaken.
* Existing historical paired data in `array-fastpaths-2x2-results.md` is performance provenance only: on/off geometric ratios 0.866768/0.877175 for fannkuch and 0.812902/0.828287 for nbody (E/K), and held-out spectralnorm 0.933680/0.921481. Only five paired rounds per cell, descriptive bootstrap intervals, historical differing runtime/emitter dependencies, and the approximately 8 ms noisy regex-redux control (ratios 1.030774/0.969431) prevent universal or exact-current-source performance claims. No new timing is asserted.
* Platform limitations: local compiler/platform and default boxing plus NONNANBOX only; no 32-bit NANBOX, concurrent mutation outside supported VM model, full sanitizer or portable-dispatch matrix was run here. Earlier review below retains its failed and interrupted runs as historical context, not current evidence.

## Frozen reviewed input SHA-256 (before equals after)

```
7c3b09abf32df196aed3e8c5296a322a78c78393d62f7445626e0f93c2003293  tools/loop-executor-call.ben
5098f72ec180082aba64961a12f01c33ea96dc91d76576646b44b8a1c3bac436  tools/loop-executor.ben
c46ffa7bd26d00f5ec9f272acfb9f5dd9d887979b360e191538d2f41eeb75b86  tools/callgraph-executors.ben
0169800a7d4c40462fbbb19ab7d95291ae575d99c3362de6b3a0ffede0c47dab  tools/callgraph-native-lib.ben
8a75492589523f880f1db71178c3d10295d04b7263748e4c364cdaac8b21807b  src/core/table.c
759b28e849d7e6a3f479318ad262bedef2db4928b2c0eac09ab5b450413c1a12  src/core/value.c
17e23e505db27901596fd33945969d6e232b6b35230c9d6d409f274f5c9eb598  src/core/vm.c
02aeb96b5e3908f24535de700b6f91aa6a655944c7f4e68c42889d9cd0435b76  src/include/bender.h
9b02e0fdc505e545c2cd2efd5b8b113a9d848565bd265c64ef24587468f5b808  test/native-call-ladder.c
fedb6fc3421bb292c53fb7aab334e4d5e087606d35399acfdd2f925b9982c7ad  test/fixtures/native-call-ladder.ben
9092cc7784f830c9f7f8785fdbb2f257d652d15cfff4247ad5527f504bcebcc4  test/native-array-alias.c
f7df8331ba3b24c5d9626daedc7fb86e3f4da9a8bed587904c16a0fee3c29f87  test/native-array-alias-emit.ben
65d803c57934e46105fb4c1230e74b2f37d1de5ded497249e2d655de152768a2  test/native-array-read-shape.py
03083cb1931efba95e582c51432f4f521da28b6fe0fe5e6264bd0ae0b4557c1b  test/suite-native-array-alias.sh
54430aeee7c9d58418c3e99626adda07b53602b0e57f5c639b0308445245e1de  test/suite-native-array-artifact.sh
61247dd8e020677e107446e8ea1a6cbb4c7b627c2b4092b3d36a6ec0c0f06216  test/suite-native-op-cost.sh
9b38f406cd14008e45884566167c2382b67334a3c14691648896ceb891a681cd  test/suite-native-diff.sh
0f3ad14cac77e596eb6935f3003a204602952d318240ca572c6eff4b56df434b  build/bender
0fa59892bf66639f2402722317a18e7510576ebca191c103a57cfa369c0a892c  build/c/bender.c
ba595d22c2116c3264ed65deda96f9d3b0c2a3cf7941d343679a1de60246edbf  docs/internals/array-fastpaths-2x2-results.md
6d9b618e13bdb553be93d4f6d3767272233958a385d356144b4b6ad1086190a6  test/native-superops.c
0ed2136dcea842b5d4e38281eec46c684908ec3c95be669618b562cfee42867a  test/fixtures/native-superops.ben
```

---

# Independent final review: guarded native array reads

AI-authored review, performed under user direction. Scope: the current dirty worktree, not a commit. No runtime or emitter source was changed by this review.

## Verdict

**NO-GO for exact-current-source certification at this point.** Review inputs changed during test execution, and the native differential matrix failed while its script was being changed. A stable source snapshot and complete reruns are required. Subject to that evidence gap, The in-range direct read is equivalent to the existing container helper and generic VM array operation; no correctness defect was found. The default-on decision is for regenerated native executor code, not for arbitrary optimized VM operations. `BENDER_NATIVE_ARRAY_READ=0` is the explicit emit-time rollback: regenerate/rebuild artifacts to take effect. Other values, including unset, enable it. The switch is not a runtime kill switch for already-generated binaries. This review does not assert portability to untested architectures or concurrent mutation outside the VM's supported model.

## Semantics and safety

* `tools/loop-executor-call.ben:253–270` tests the live boxed callee's array tag, exactly one argument, `bender_checkint`, then live count and element storage. `src/core/table.c:234–255` accepts the same cases; `src/core/value.c:453–481` uses the same integer/range predicate in the VM. Under the valid array invariant `count >= 0`, unsigned comparison rejects negative `int32_t` and indices at/above count. All refusals return to the original helper and then the ordinary VM path, preserving range/type errors rather than fabricating nil.
* Arrays are distinct tagged values; they have no table prototype lookup or abstract getter hook. Tables, structs, abstract values, keywords, symbols and wrong-arity calls stay on their own existing dispatch/fallback. The review does not claim all independent native call optimizations are re-proven here.
* Callee and fused key are copied before destination assignment; ordinary argument remains on the pending stack until commit. Destination/callee and destination/key aliases are exercised; receiver/key same-slot refusal is exercised. Live object, count and data are reloaded at each hit, so mutation and backing-store growth are not cached. Boxed heap elements are copied intact.
* Poll is after pure read and before destination/stack mutation. `bender_native_poll` (`src/core/vm.c:463`) checks interrupt/quantum only: it cannot allocate, collect or call user code. On interrupt `NX_EXIT` publishes the original call PC and flushes counters; destination and pending stack remain unchanged. There is no retained array/data pointer across a poll, GC or exit. On success the boxed value is committed then stacktop reset and execution resumes at next PC, like the existing helper. These claims rely on the current poll implementation and valid rooted VM frames.
* The emitted checks use public boxing helpers and copy `Bender`; no hard-coded NANBOX data representation is introduced. Both platform-default boxing and a separately compiled `BENDER_NO_NANBOX`, quantum-2 focused harness passed; 32-bit NANBOX was not executed.

## Evidence

Scratch root `/tmp/array-review-HqhbFp` contains logs and generated artifacts; paths are ephemeral. Build used the pre-existing `build/bender` and amalgamation, whose hashes are below; their modification timestamps postdate reviewed runtime source. Generated-source tests use current tools, but timestamp is not an independent reproducible-build attestation of the executable.

* `test/suite-native-array-alias.sh`: PASS, explicit assembled `CALL_1` aliases and refusal.
* `test/suite-native-array-artifact.sh`: PASS, same output/cache off/on/off regeneration and execution, shape strips exactly back to off.
* `test/suite-native-op-cost.sh`: STOPPED before completion at the parent agent’s request after input changes; partial results are not a matrix pass. It covers off/on/unset, generation 1, budget 1/2, portable dispatch, no interrupt, default, telemetry disabled, disabled runtime, ASan/UBSan. Focused harness includes negative, empty, oversized, fractional, non-number, arity, mutation/growth and original-PC interruption checks.
* Independent focused NONNANBOX build of `test/native-call-ladder.c`, on and quantum 2: PASS. Initial manual command had unquoted preprocessor include paths and failed to compile; corrected invocation passed. This was a command error, not a source failure.
* `test/suite-native-diff.sh`: FAILED mid-run after its file changed concurrently: shell reported line 108 `st/fixtures/native-identity-key.ben: No such file or directory`. Identity, prototype, hooks and GC subcases preceding failure passed, but the full matrix did not. A rerun was started and then stopped at the parent agent’s request; it did not complete.
* Prior frozen artifact `bench/results/array-inline8-bb11f378/evidence.sha256`: all 71 entries verify. Independently re-read both 48-record 2×2 and held-out timing JSONLs: all returns 0, all 48 stdout paths unique per dataset, every recorded file exists and its SHA-256 matches, eight retained cells have sample IDs 0–4. Recomputed paired read1/read0 geometric ratios: target fannkuch E/K 0.866768/0.877175, nbody 0.812902/0.828287; control spectralnorm 0.933680/0.921481 and regex-redux 1.030774/0.969431. The last control is noisy and inconsistent; five pairs per cell and historical observational timing do not establish universal speedup.
* Historical timed E/K emitter has SHA-256 `e877989d1f3dc10209aedfd7b14a35dac8eda577f1d07be52fa4e06be2d05b73`; direct diff versus current emitter changes only the default selection and comments, so explicit 0/1 guard-generation code is unchanged. Other historical emitter/runtime inputs also differ, so timings are supportive historical evidence, **not an exact-current-source performance replication**. The current AOT shape and semantics were separately tested.

Timing input SHA-256: target `8602cc6e0857846957eef7771fbf6968bf28d303dc9df43ca7545ea35e6d58b9`; control `d87046519c2ad491b382d241d42acdd096f9619ee89ccc90f96760538fb879e9`.

## Exact reviewed input SHA-256

```
7c3b09abf32df196aed3e8c5296a322a78c78393d62f7445626e0f93c2003293  tools/loop-executor-call.ben
e41f4ef0f5bd28dcc576e7cd1aa6afdb7cdfaa40e33a325b2cd485816d23eb5b  tools/loop-executor.ben
c46ffa7bd26d00f5ec9f272acfb9f5dd9d887979b360e191538d2f41eeb75b86  tools/callgraph-executors.ben
0169800a7d4c40462fbbb19ab7d95291ae575d99c3362de6b3a0ffede0c47dab  tools/callgraph-native-lib.ben
8a75492589523f880f1db71178c3d10295d04b7263748e4c364cdaac8b21807b  src/core/table.c
759b28e849d7e6a3f479318ad262bedef2db4928b2c0eac09ab5b450413c1a12  src/core/value.c
17e23e505db27901596fd33945969d6e232b6b35230c9d6d409f274f5c9eb598  src/core/vm.c
02aeb96b5e3908f24535de700b6f91aa6a655944c7f4e68c42889d9cd0435b76  src/include/bender.h
9b02e0fdc505e545c2cd2efd5b8b113a9d848565bd265c64ef24587468f5b808  test/native-call-ladder.c
fedb6fc3421bb292c53fb7aab334e4d5e087606d35399acfdd2f925b9982c7ad  test/fixtures/native-call-ladder.ben
9092cc7784f830c9f7f8785fdbb2f257d652d15cfff4247ad5527f504bcebcc4  test/native-array-alias.c
f7df8331ba3b24c5d9626daedc7fb86e3f4da9a8bed587904c16a0fee3c29f87  test/native-array-alias-emit.ben
65d803c57934e46105fb4c1230e74b2f37d1de5ded497249e2d655de152768a2  test/native-array-read-shape.py
03083cb1931efba95e582c51432f4f521da28b6fe0fe5e6264bd0ae0b4557c1b  test/suite-native-array-alias.sh
54430aeee7c9d58418c3e99626adda07b53602b0e57f5c639b0308445245e1de  test/suite-native-array-artifact.sh
61247dd8e020677e107446e8ea1a6cbb4c7b627c2b4092b3d36a6ec0c0f06216  test/suite-native-op-cost.sh
064118a7d6a0edac69cc7959c62240efe1c4db25a760ddcff64caedd2df0b70f  test/suite-native-diff.sh
6c027639b98e7891d1e2cd256c6c532d468d81562702f11584b6b5a4ddb2e8bc  build/bender
9f9590a07c794605316eb87a62d90443ce1fe2507e31ab77c56edba4833ecf9e  build/c/bender.c
ba595d22c2116c3264ed65deda96f9d3b0c2a3cf7941d343679a1de60246edbf  docs/internals/array-fastpaths-2x2-results.md

```

## Concurrent input changes

The recorded hashes are the initial snapshot, not all current at completion. During execution `tools/loop-executor.ben`, `test/suite-native-diff.sh`, `build/c/bender.c` and `build/bender` changed. Their observed replacement SHA-256 values were respectively `5098f72ec180082aba64961a12f01c33ea96dc91d76576646b44b8a1c3bac436`, `9b38f406cd14008e45884566167c2382b67334a3c14691648896ceb891a681cd`, and `0fa59892bf66639f2402722317a18e7510576ebca191c103a57cfa369c0a892c`. The build/bender initial and final hashes also differ; see the final hash below. A test spanning such a change cannot certify either snapshot. Freeze the worktree and build inputs, hash before and after, then rerun all controls.

Final observed `build/bender` SHA-256: `f2db93a8c48da9be854179f8df2a76abc8e5349b1019e246cf5313ee58259c54`. Long-running matrices were stopped on request. The earlier alias, artifact and NONNANBOX passes apply only to their observed build and inputs, not a frozen final snapshot.
