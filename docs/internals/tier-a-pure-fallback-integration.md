# Exact pure Tier-A boxed fallback integration

This note and the implementation/testing described below are AI-authored under the user's autonomous optimization direction. They do not imply the user implemented the code.

## Integrated revision

Parent merged the reviewed candidate into **b92955bd8e6123bf3ffc3b9b9eba5ec849b26bda**, preserving:

- `6541c648` — exact pure division leaf guards, preserved original boxed fallback and VM-owned original storage/scoped rooting.
- `3fdfd95e` — completed-native logical PGO observation with exception-safe host metadata allocation.
- `efe833be`, `559a103c` — bounded gate evidence and preserved stdout records.

The implementer verified the merged tree exactly equals candidate `559a103c`, with clean tracked state before the smoke. No production source edits or push occurred during integration.

## Bounded post-merge execution

All commands ran serially from MAIN `/Users/pankajdoharey/Development/Projects/janet` using freshly rebuilt main-worktree products, **not** an external source checkout. Profile-sensitive fixture/AOT/cache paths used unique external roots. There was no source-identity mismatch requiring a workaround.

1. `make -j2 NATIVE_EXECUTORS=1 build/bender build/libbender.a build/bender.h` — exit0. Compiler, archive, configured header, amalgamation/config/source hashes recorded. Native mode is enabled. `nm` confirms leaf lookup/install/observe helpers and absence of the opt-in test injection symbol.
2. `python3 test/tier-a-pure-fallback.py --bender build/bender --artifacts-parent <external TMPDIR>` — exit0; creates unique source/profile/generated root `tier-a-guard-dbzcdr2b`. Training output is3 2 and actual emitter structural assertions pass.
3. `build/bender tools/mkimage.ben <unique-source> <image.c> --native <generated-native/native-names.txt>` — exit0. Compile/link generated image/native.c against MAIN configured header and archive with `cc -std=c99 -O1 -g -ffp-contract=off -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_EXECUTORS -I<MAIN/build> ... -lm -lpthread -ldl` — exit0. Image run exit0, stdout **3 2**, telemetry **hits2/fallback0**. Raw symbol remains private/local.
4. Actual-generated-wrapper C regression compile/run — exit0; supported native calls, unsupported boxed numeric/type/arity behavior, callback-once/error/source-PC preservation and installer refusal checks. Profile regression compile/run default, strict warm and strict cold — all exit0. Default verifies profiling-off stays off,500 native logical calls attributed to saved original, fallback return-only accounting. No boxed replay to manufacture profile rows.
5. Unchanged `./build/bender test/suite-autopgo.ben` with profiling enabled/private external cache/AOT — exit0, **98/98 tests passed**. Native images report500 actual hits; forced diagnostic base and sidecar have original half identity andcalls500. Root `tier-a-merged-autopgo-b92955bd-3bjp_u68` is external, not a nested source ancestor.

Exact commands, exits, generated/header/archive hashes, outputs and diagnostic profile identities are checked in at `bench/results/tier-a-pure-fallback-postmerge-b92955bd/`. Runs1–4 intentionally use `BENDER_NO_PROFILE=1` except driver training/explicit profile control; autopgo smoke leaves it unset. That distinction does not disable PGO self-tests.

## Prior identical-tree gates

The source candidate's completed serial verification was not repeated unnecessarily after merge: **normal193/193**, unchanged stock lane default/0/2 **582/582**,11 explicit native/GC shell gates, explicit new producer/runtime controls, fresh native-off observation/context checks, and23 successful compatible fatal sanitizer steps. See `bench/results/tier-a-pure-fallback-3fdfd95e/README.md` for exact provenance and preserved causal failures. Native-off hash records refer to that historical mode before native-on rebuild, not one archive claimed to match both layouts.

The fatal sanitizer contract retains both heap/global ASan and UBSan, with existing macOS custom-stack flags `-mllvm -asan-stack=0`, leak detection off and fatal diagnostics. Stack/leak exclusions are explicit. Genuine NARROW scoped retention and strict profiling ownership failures were reproduced and resolved before full gates; they remain recorded, not relabeled passes.

## Exact delivery scope and limits

This increment protects only the certified unique entry-file fixed-arity two-word `divf2,0,1; ret2`, long/long→long wrap-policy leaf. Wrapper checks installed original, arity/type/finite/integral/int32/domain/signed-zero before casting/raw division. Unsupported inputs call the preserved original once and return boxed outcomes. Completion bookkeeping is separate from direct-callable maps, the raw kernel is private/wrapper-only, and fail-closed source/shape/membership plus canonical installer marshalling retain original name/metadata and current-VM rooting.

This is **not** general deoptimization, post-effect replay, standalone native hardening, full-stacktrace or new yielding-callback parity, arbitrary-image authentication, or a speed/memory claim. Tier B and public numeric policy remain unchanged. The multiform ev/thread witness does not independently prove asynchronous completion; pthread/context and ordered process lifecycle checks do. No additional worker-specific transport guarantee is claimed.

Broader Goose object lowering/elimination, compact captures, destination construction, stronger BCE and top caching remain pending. Integration of this narrow correctness/coverage improvement does not complete that mission.
