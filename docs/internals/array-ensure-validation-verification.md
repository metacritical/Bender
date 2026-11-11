# Array ensure growth validation: AI-authored safety prerequisite

## Scope

User-directed prerequisite before considering experimental array backing coallocation. Correctness source/test commit `82551fbd4239eb93bd4fa2ca1aa7a4bd980958b4`, based on integrated master0b5e07ba. Files only src/core/array.c, test/suite-array.ben, test/c/test-array-ensure-validation.c. No coallocation, ownership flags, array layout, native emitter, ABI or global GC policy changes. This increment is **not optimization completion**.

Existing sufficient-capacity early return remains before validation, including direct C nonpositive-request/invalid-growth no-ops when capacity suffices. Public array/ensure still rejects nonpositive requested capacity. Actual resize now requires positive request/growth, int64 product with existingINT32_MAX saturation, sufficient target for request/count, checked size_t byte multiplication before allocator. Errors use specific positive-growth message and existing `array overflow` convention, distinct from fatal OOM. Data/capacity and resize-pressure publication occurs only after successful realloc.

GC pressure subtraction is widened to int64 before size_t conversion/multiplication. This removes signed subtraction UB for reachable negative constructor capacity; it deliberately preserves **defined unsigned size_t modulo accounting**, not an overflow-free or new saturation policy. Constructor policy unchanged.

## Failing-first evidence

Original-source isolated amalgamation and bounded watched-payload probe observed request2/growth0→0bytes, growth-1→18446744073709551600bytes, growthINT32_MIN→0bytes on host Bender8/size_t8. Both direct C and public binding reached those requests. Hook recorded then escaped **before libc resize**, so no hazardous zero/huge allocation or out-of-bounds access executed. Array state preserved by controlled interception, postescapeGCvalid. Contract probe exited1; tracked C regression against original source exited134 at validation assertion after catching0byte request. No unsafe original language resize run. No platform realloc0 behavior claim.

First fixed-source test incorrectly demanded globalpressureunchanged across panic and itself allocated a comparisonstring; exit134 preserved as test assumption failure. Read-only cause: real bender_panic→bender_cstringv→gcalloc charges error allocation. Corrected test independently measures the same REALpanic errorcharge under same rootedreceiver/noactivefiber state; actual rejection must charge exactly that amount, no resizecharge, with allocating comparisons removed. Productionpanic not replaced/suppressed. Original and failed assumptions retained, not relabeled green.

## Frozen input hashes

- src/core/array.c `fbc25f487a5a2141aea7822cde5cba5efaf90a5edcde22fdb0256f0c5b339584`
- test/suite-array.ben `a5b2a21168e4a96ff7fa623ff6b98a4c507106ce68e5ebb940a43137ccf49c03`
- test/c/test-array-ensure-validation.c `acb8829cb5482b31667b0a9f3ba52bedb2bc89078431e5810817ffcb643c285c`

Reverified after all gates, source/test unchanged. Independent reviewer20ab accepted frozen source/test and parent authorized commit/gates. Shared C0/N1 generation helpers unchanged. Cfixture actual source include and allocator/OOM hooks are test-only, not public production hooks.

## Accepted serial verification

| Phase | Result / exact coverage |
|---|---|
| Focused before long gates | normal C0; language69/69; fatalcombined C arena0/1 each0; matchingfatalcombinedlanguage arena0/1 each69/69 |
| Current normal | sourcefresh make-j1all0; fail-fast **make-test-equivalent192/192** (143.ben suites+48examples+straggler), explicitlane0/profilingenabled |
| Current lane | unchanged stock tools/check-lanes.py default/0/2,193cases/mode including straggler+implicitexit: **579/579**; external firstfailuremonitor never intervened |
| Current native | sourcefresh nativebuild, explicitfresh N1 nativeLENGTH, public scratchreentry, nativearrayresult/nativeABI/array/marsh/fibercapture5suites, stockforcedquantum: all actualexit0 |
| Existing native matrix |7configs budget1/budget2/portable/nointerrupt/census/disabled/combinedsanitized: allpassed with opcode/mixed/closureguards/AOT/GC semantics; selected5/emitted5 continuation attempts, actualON86/OFF0chains, conservedtotal306 |
| Bounded additional fatal matrix |macrooff/on×arena0/1,16VMsuites percombination=64suite executions; array C+scratch percombination=8; plus1normalC. **73executions**,9builds separate, actualexit0 |

Additional fatal16VM suites: array,marsh,fibercapture,processheaps,gcowner0barrier,gcminor,gcarena,gcarenatrim,gcslabpages,gcstress,gcqueuedfibermark,gclazyattach,debug,compile,asm,interrupt. Current native AOT array/ABI checks are not mislabeled sanitized products. Scratch test uses current matching archive/runtime; no allocator-count claim because BENDER_ALLOC_COUNT notenabled. Native N1 historical result not substituted: explicit current-source N1 runner reran successfully against currentarray runtime.

Machine-readable command journal records285command records, every actualexit0/no timeout (build commands separate from semantic counts). Stock lane case journal separately579exits0; initial failed checker launch separatelyexit1beforecases. Native nestedredirected34logs scanned during phase; final scan2810logfiles across gate/evidence roots found0fatal ASan/UBSan diagnostics,48knownstackwarninglogs retained.

Native matrix is clearly an **equivalent**: only established sanitized-case suffix `-mllvm -asan-stack=0` added for macOS fiber-stack compatibility; original/equivalent hashes and exact substitution recorded. Stock cases/assertions/thresholds not weakened. Standalone forcedquantum and stockchecker unchanged.

Fatal flags `-O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -mllvm -asan-stack=0`; macro nativeon adds BENDER_NATIVE_EXECUTORS. ASAN_OPTIONS=`detect_leaks=0:abort_on_error=1`, UBSAN_OPTIONS=`halt_on_error=1:print_stacktrace=1`. ASan leak/stack instrumentation absent, heap/global+UBSan remain fatal. Known no-return/stack-switch warnings and language binding-shadow warnings preserved. Full normal/lane PGO tests profiling enabled; only explicitly labeled focused witnesses disable profiling.

## Assertions and ABI limitation

C fixture rejects0/-1/INTMIN before watched payload allocator in both direct/public paths; data/count/capacity/flags/element/shadowroot invariant, callback0, errorbytes exact, noresizepressurecharge beyond independently measured realpanic, forceGCafter. No-op invalidgrowth/nonpositivedirectrequests preserve exactstate; publicnonpositiverequest stillerror. Realgrowth1/2→capacity2/4, content/count intact and push/GCusable. SaturatedINTMAXgrowth2 request watched before allocation. Controlled allocatorNULL invokes test-only OOMescape; onevalidsizeattempt and allstate/resizepressureunchanged before cleanup. Real negativeconstructorINTMIN→ensure1 allocates smallstorage, widenedpressurearithmetic and postpushGCvalid.

Actual hostsizeof(Bender)=8,size_t=8. Positiveint32target cannot overflow hostsize_t bytes; byteoverflow rejection branch dynamically **not exercised on32bit**. Fixture conditionally expects preallocator overflow on a relevant ABI; host only proves watchedsaturation computedbytes with no giant allocation. No spoofedsizeof/header or arbitrary forgedarray test. General externalC misuse beyond valid APIobject state not newly certified.

## Gate setup correction, preserved

Fresh external gitarchive avoided repository-ancestor profile ambiguity; entry/import continuation profile preflight exactly1realpath each. First unchanged stocklane launch failed BEFOREanycase because external archive lacked.git, gitrevparse128/checkerexit1. Preserved logs/result, not array/lane semanticfailure. Narrow read-only checkermetadata correction uses resolved actual GIT_DIR via rev-parse--absolute-git-dir, exactexternal GIT_WORK_TREE, GIT_OPTIONAL_LOCKS0. Preflight HEAD82551fbd, emptytracked diff, showtoplevel exactexternalroot, sourcehashes valid. No gitmutation under thatenvironment. Fresh lane-stock-v2 then579passed. Normal192not rerun for metadataonly correction.

Current gate root `/private/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/array-gates-82551fbd-riwkpobm/repo`; raw logs/artifacts preserved there and worktree tmp/array-gates-82551fbd. Bounded committed evidence under bench/results/array-ensure-82551fbd contains summaries/preciseargv+env+exits/selectedlogs/hash manifests, no binaries or whole generatedsources. Original failures and focusedreview records included. Parent integrates/rebuilds master separately; no push/masteredit/performance/coallocation work. After evidence commit implementer STOPPED.
