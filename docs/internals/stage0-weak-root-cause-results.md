# Stage 0 weak diagnostic root investigation

**Verdict: NO-GO.** This AI-authored investigation did not establish a unique retaining root, nor a non-rooting positive/negative oracle for a compiler-publication fixture. No new test fixture or production runtime changes are justified. In particular, a prior weak read is not necessary for the observed first-major retention. Two post-removal majors cleared the entry in the scratch cases below, but that observation alone does not prove root exclusivity or safety across the publication paths.

## Scope and reproducibility

Initial working tree was clean at `eab42541bec17cd245115927d6836e44bdc4f09c`. Existing `build/bender` and `build/libbender.a` were used without rebuilding; their correspondence to HEAD was not independently verified. Platform is macOS arm64. Scratch sources and native output were generated under `/tmp/stage0-root-investigation` (ephemeral). No production files were edited. Scratch trials only inspect the weak slot after the final post-removal major; positive tests explicitly read before removal where noted, and never read between post-removal majors. The pre-existing diagnostic necessarily performs its prior read. A nil weak value is evidence of clearing, not by itself proof of exclusive prior reachability.

## Generated forms and collector traversal

`disasm check-held` from the committed diagnostic gives four slots, with key sequence `(get 0 2 3)`, `(ldn 3)`, `(neq 2 3 0)`, `(jmpno 2 2)`, `(ret 2)`. The get puts B in slot 0, the comparison writes slot 2, and there is no subsequent explicit slot-0 clearing in that function. The symbol map reports only compiler temporary `_000005` in slot 2 for instructions 7–11; it is not a liveness map for all slots. This shows a possible transient root while the frame is active, not that this slot remains a root after return. `bender_fiber_popframe` shrinks `stackstart`/`stacktop` to the popped frame boundary; `bender_fiber_funcframe` initializes unused new frame slots to nil. Thus it is not valid to infer a returned helper's old slot is marked merely because its storage remains allocated.

`gc_roots.c:bender_mark_roots` visits the root fiber, explicit roots, compiler stack and other runtime roots. `gc_mark.c:bender_mark_fiber` marks last/in/out values and, for resumable fibers, the argument stack and **all** slots in active frames, not compiler liveness-filtered slots; it also marks frame functions/environments. Weak arrays do not mark their entries in `bender_mark_array`. Major collection advances the epoch, clears listed stamps, marks roots and calls `bender_sweep`, which runs weak-drop before heap sweep. Weak-drop calls `bender_check_liveref` and nils dead entries. These observations constrain plausible paths but do not identify which root marked B in the failing case; other retained objects, root fibers, compiler state, or collection timing need direct root-path instrumentation to distinguish.

Generated native/source inspection: `BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 build/bender --aot test/tools/stage0-weak-oracle/diagnostic-root.ben --native --no-auto-pgo -S -o /tmp/stage0-root-investigation/native` succeeded. The native report identifies setup (3 slots, 11 instructions) and check-held (4 slots, 11 instructions) and skips both as zero-arity thunks; generated native executor inventory is empty. `native.c` is the generated AOT image embedding VM bytecode, and `native-native/native.c` has no installed native functions. This is not evidence about a selected native implementation of the diagnostic, nor a native runtime parity test.

## Scratch experiments

Each case builds a unique array in `setup`, puts it in a strong holder and a weak array, runs the indicated pre-removal action, clears the holder, performs majors, and only then checks the weak entry. The reference committed `oracle.ben` with **no pre-removal major** passes its one-major negative control.

| Pre-removal scratch action | One post-removal major | Two post-removal majors |
|---|---|---|
| major only; **no weak read** | retained | cleared |
| major plus returned helper's weak read and assertion | retained | cleared |
| mutable local explicit `set` to nil after read | retained | cleared |
| separate read-return helper | retained | cleared |
| separate fiber, returns nil | retained | cleared |
| nested returned function boundary | retained | cleared |
| mutable array indirection, cleared | retained | cleared |
| tuple indirection | retained | cleared |
| `try` protected helper | retained | not run |

The language has no exposed `pcall` binding in this environment: the attempted `pcall` variant failed compilation (`unknown symbol pcall`); `try` is a related protected-call experiment, not proof of identical implementation. Three-major versions of the first eight rows also cleared. Comparisons are scratch observations on this build, not a guarantee of exactly two majors, nor proof that a read cannot create another root in other shapes. A pre-removal major alone changes this particular result, so attributing the committed diagnostic solely to a stale result of `(get weak 0)` is unsupported. `put` returns the holder itself; it is not a returned old B. No direct tracing of the retaining edge was performed. Follow-up needs instrumentation that reports actual mark ancestry and the active frames/fields without rooting B, plus matched source/bytecode and controlled collection sequences; any hypothetical root path remains unproven.

## Exact test results

Commands were run on the prebuilt tree, no production edits. `test/tools/stage0-weak-oracle/run.sh` passed: C `minor_present=1 fiber_present=1 fiber_kind=2`, Bender negative control passed. It also passed with `BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1`, with `BENDER_GC_SCOPED_FULLROOTS=0`, and with `BENDER_GC_ARENA=0` (kind 2); `BENDER_GC_SCOPED_MODE=global` passed with kind 0. This pre-existing C control observes weak entries during its sequence; it is not the post-final-major-only scratch protocol or an exclusivity proof.

* `build/bender test/suite-gc-minor.ben`: 12/12 pass.
* `build/bender test/suite-gc-stress.ben`: 25/25 pass.
* `sh test/suite-gc-scoped-stale-stamp.sh`: pass, 30/30 scoped work minors.
* Historical prebuilt `sh test/suite-gc-major-pressure.sh`: **FAIL**, exit 134, assertion `advanced == 1`, `majors_advanced=0`, `next_collection=0`, `limit=7990320`. A later clean investigation reproduced the exact values with a plain runtime linked to the forced-native telemetry fixture and passed a matched native build, classifying a build/test-mode mismatch; the original prebuilt archive's exact mode remains unverified. See `gc-major-pressure-failure-investigation.md`.
* `build/bender test/tools/stage0-weak-oracle/diagnostic-root.ben`: expected diagnostic failure, `unheld referent must clear`, exit 1.

No broader GC or sanitizer coverage is implied. The clean matched-mode investigation resolves the current reproducible failure as a configuration mismatch, but does not establish the exact provenance of the historical prebuilt archive or broader GC correctness. No runtime change was made.
