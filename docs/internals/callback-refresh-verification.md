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

The separate callable-ARRAY optimization remains frozen/unmerged, with its custom FP-environment limitation and actual-hit/performance gates unresolved. This correction and its integration evidence do not authorize that optimization.

## Post-merge registered smoke

After independent integration approval, merge `df1ba3e75492f76c6168bac69e5b14191f69e604` preserved the three reviewed commits. Its tree was verified identical to `b4bd1c31b7a420a6892585ba76db2c4ae8a6632b`. An AI-authored post-merge check forced a matching main-worktree rebuild with `make -B -j2 test-callback-refresh`, native disabled, assertions enabled, `CFLAGS=-O2 -g -ffp-contract=off`, lanes zero, lane pages one, and private cache/AOT/temp directories from the first bootstrap. Profiling was disabled only for this focused smoke, not the earlier full suites.

The command exited **0**. Both registered Python checks passed, and the registered C fixture reported `AI-authored corrected callback refresh ordinary contracts passed cases=72`. Existing compiler warnings were retained. The full normal/lane matrices were not repeated because the merged source tree was identical to the gated tree. No push occurred.

Command, environment, output and result records reside at `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callback-postmerge-df1ba3e-b03_1hjr/`. SHA256 identities:

- Runtime: `36575f5995b3e5d98527811769a5230913c7ddae7bfff03c8a7609347843644b`
- Archive: `ad32331fcf7d781ae3303c5ac3d33fe1574a342ddc8ed3d6a24d31d81ec43c5a`
- Configured header: `95b9b4fe1c61eced930f6885a660d74af304732a0ed30ba3f6bf07059a158fd3`
- Amalgamation: `f5a2cb10af93b1ce13c0effd66e60509730fe2bb8fa5125d04fc5479be30302a`
- Result JSON: `2a9892a788f1a8ef7fe0f2c5d310c46452d173bb5365aee4004c51d99ecdadb4`
