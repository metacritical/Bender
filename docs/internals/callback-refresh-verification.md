# Synchronous callback stack refresh: integration evidence

AI-authored defensive correction, tests and verification under user direction. This is a correctness fix, not a performance claim. Main was not modified during preparation; no push performed. Integration awaits consolidated independent source/artifact/result review.

## Changes

- Runtime commit `b3a078fe627c601b9e70eb32eada16f08063756d`: refresh cached stack immediately after successful keyword resolution in CALL and TAILCALL; CALL nonfunction holds boxed result, refreshes, then stores. Original commit/error/frame/poll/tail-return behavior retained. Adds safe ordinary72-case fixture and source-order gate.
- Registration commit `3e056d2995dc0b5f62e69bbe2c16e535c7649d52`: `make test-callback-refresh`, included by `make test`, uses current amalgamation/config/compiler/native ABI/link/RUN flags with assertions; checks generated-source correspondence. Examples fail immediately on failure. Make CI retains sanitizer/cross compiler flags and Python prerequisites. Normal `make all` remains build-only. MSVC/Meson-specific runners are not claimed covered by the Make target.
- Runtime vm.c SHA256 `13c29de287a1d392ef82fafc6612978f036117b5f70386ccadd5b96e5ad20fc1`; Cfixture SHA256 `9fdeb3c014482f3e7df8623ddb8724ee1e9a692a626fafc23be5142c97b27ff9`. Registration does not change either.

## Results and preserved failure

| Gate | Result |
|---|---|
| Corrected normal source/config + lexical + ordinary fixture | Pass; actual72groups |
| Compatible fatal ASan+UBSan same safe fixture | Pass; actual72groups; stack instrumentation/leak detection excluded |
| Existing normal standard members on runtime commit |193/193 pass |
| Unmodified stock lane default/0/2 matrix |582/582 pass |
| Existing C fiber call-chain gate |Pass |
| First native stock gate in nested checkout |Failed: empty continuation manifest; preserved |
| One unchanged native stock gate in external checkout |Pass:5selected continuations and full executor matrix |
| Registered make target and actual make test |Pass; actual72groups/default194entries |
| Native-on and compatible fatal registered targets |Pass; actual72groups each |
| Safe subordinate exit37 substitution |make test exit2/Error37 propagated |
| Optimized Python negative control |Explicit rejection/make exit2 |
| CI configuration |Parsed/checked locally; remote CI not run |

Native failure was not weakened or erased: nested source's relative fixture identity matched two ancestor-rooted realpaths. Emitter deliberately rejects ambiguous profile source identity, despite real measured edges. External exact-same committed source preflight established one path for both fixture units; unchanged thresholds/stock suite then passed. No runtime source change or threshold adjustment between attempts. Evidence supports checkout-placement classification, not a tolerated empty manifest.

## Local evidence inventory

All paths relative to original repository workspace; ignored artifacts are retained, not committed binaries. External artifacts are enumerated with absolute paths in their hash manifests.

| Evidence directory / final manifest | SHA256 |
|---|---|
|tmp/vm-callback-refresh-normal-936307c8/FINAL-EVIDENCE-SHA256.json|b16248bc0d76421c55ae8ee5e9ec3ff4d8a8460235424a6305f82bc333f6d5e6|
|tmp/vm-callback-refresh-fatal-936307c8/FINAL-EVIDENCE-SHA256.json|35d2feb6bcac41900855791680bfc04856160b545ba78c755eddec20c7b0ad59|
|tmp/vm-callback-regression-b3a078fe/FINAL-EVIDENCE-SHA256.json|4cd6778b10772d73abdc3ee48c4fd17c6457cddcb0a8f87f56cee9932ac6feeb|
|tmp/vm-callback-native-discriminator-b3a078fe/FINAL-EVIDENCE-SHA256.json|ba96f9963a9272c7111278e1eeea238a25299a19b9ee6b7fcc404def23e996a0|
|tmp/vm-callback-test-registration-evidence/FINAL-EVIDENCE-SHA256.json|9d370b824f71f1a37afbbb4b99c612df180448367249efa892ad3eb322e300f5|

Commands, environments, actual flags, compiler/source/generated-header/amalgamation/archive/runtime hashes, raw stdout/stderr and natural exits accompany manifests. Initial fatal evidence was explicitly reused for unchanged committed runtime source, not described as rerun; registration target was subsequently separately exercised in compatible fatal mode.

## Limits

Only supported synchronous callbacks preserving current fiber/frame/function/committed PC are covered. No deliberate unsafe baseline relocation/crash reproduction, forced backing movement or stale-storage inspection. Callback assertions observe authoritative caller identity; lexical ordering separately checks refresh-before-use, not machine-local-stack instrumentation. Collection requests can be deferred by gclock. No arbitrary frame mutation/cancellation guarantee. Known custom-stack sanitizer/link warnings retained; no new suppressions; no complete stack/leak coverage claim. Cross/Windows/remote CI not executed locally.

The separate callable-ARRAY optimization remains frozen/unmerged, with its custom FP-environment limitation and actual-hit/performance gates unresolved. This correction and its integration evidence do not authorize that optimization. Stop for consolidated review before merge.
