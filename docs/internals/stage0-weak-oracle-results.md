# Stage 0 weak-array oracle calibration

**Verdict: NO-GO for a non-rooting oracle in the pointer-publication fixture.** These AI-authored test-only experiments calibrate selected weak-array behavior; they do not prove that an object is reachable *only* through the intended compiler-generated root at a collection point. The user requested that proof and prohibited runtime edits.

## Fixtures and root discipline

`test/tools/stage0-weak-oracle/run.sh` compiles `oracle.c` against the existing `build/libbender.a` and runs it and `oracle.ben`. C creates a unique mutable array B in a helper, inserts it into a rooted ordinary holder and a rooted weak array, and returns neither B nor its address. The only intentional strong edge to B is the holder slot. Both containers, the environment, function, and test fiber are explicitly rooted; B is never separately rooted. After a positive major test the holder slot is set to nil, then minor, fiber minor, and major are forced. The only post-collection weak observation tests the stored value's nil tag; it does not unwrap, dereference, print, compare addresses, or store the referent. No finalizer or diagnostic array is used. No B address is dereferenced after any collection. C locals are not registered roots under the explicit API, but machine code and unregistered VM/compiler roots were not independently audited. Assertions report labels and booleans only.

The positive control holds B across minor, fiber minor, and major; the negative control removes the edge and checks that a major clears it and a second major leaves it clear. Minor/fiber observations are recorded, not required to remain present: `gc_sweep.c` includes a quarantine cap-drain path which can weak-drop before a major. Ordinary weak-drop runs at major and replaces dead array entries with nil (`gc_sweep_heaps.c`); scoped and global minor collection do not ordinarily clear weak entries. `fiber_kind` is the runtime's `bender_fiber_minor_last_kind`: 2 scoped work, 0 global fallback, 1 no work. The test allocates B on the host heap, not specifically on the test fiber's owned heap, so this is not proof of owned-object scoped reclamation.

The Bender negative control avoids *any* read of the weak entry before the final major; it clears the holder after `setup` returns. `diagnostic-root.ben` intentionally performs a prior weak read for the positive control; it is a **failing diagnostic**, not part of the passing runner. On this build its final clearing assertion fails even when that read is in a returned helper. Removing the prior read makes the same test pass. This demonstrates an observation-sensitive retention, not its exact cause: stale/live VM slots or another compiler/runtime root are possible and have not been proven. A nil result after the final major shows clearing in this case; a non-nil result cannot distinguish intended liveness from an unintended root. Never use this diagnostic as the oracle for B.

## Results on current prebuilt tree (macOS arm64)

| Run | Result |
|---|---|
| default | C pass: minor=1, fiber=1, kind=2; Bender negative pass |
| `BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1` | same, pass |
| `BENDER_GC_SCOPED_MODE=global` | pass, kind=0 (fallback) |
| `BENDER_GC_SCOPED_FULLROOTS=0` | pass, kind=2 |
| `BENDER_GC_ARENA=0` | pass, kind=2 |
| C fixture `-O0`, `-O3` | pass; existing runtime unchanged |
| C fixture ASan+UBSan `-O1` | pass, `ASAN_OPTIONS=detect_leaks=0`; **fixture only**, prebuilt runtime not instrumented |
| `suite-gc-minor.ben` | 12/12 pass |
| `suite-gc-stress.ben` | 25/25 pass |
| `suite-gc-scoped-stale-stamp.sh` | pass, 30 scoped work minors |
| `suite-gc-major-pressure.sh` | **FAIL**: `advanced == 1`, `majors_advanced=0`, `next_collection=0`, `limit=7990320`; cause not established |
| `diagnostic-root.ben` | expected experiment failure: unheld referent not cleared on that major |

A separate attempt to compile the runtime and fixture with ASan+UBSan using `build/c/bender.c` failed to link (undefined runtime symbols); this is not a runtime sanitizer pass. No runtime rebuild or production edits were made. The C fixture sanitizer run cannot detect uninstrumented runtime memory accesses, and neither sanitizer coverage nor the GC matrix is exhaustive.

## Remaining proof obligations

A publication fixture needs independently verified root-set and generated-code/VM-slot visibility at every transition, a demonstrably unique B with no diagnostic or historical VM references, positive and negative controls that do not themselves root B, and valid post-collection observations across actual owned-fiber, global-minor, and major paths. In particular, this calibration does not justify dereferencing B or a saved address after a collection, nor interpreting survival as evidence of the intended publication root. Resolve the existing major-pressure failure and run fully instrumented runtime builds before claiming a broader GC gate.
