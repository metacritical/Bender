# C0 bounded inventory — final verification handoff

AI-authored implementation, tests and evidence under the user's narrowed compiler roadmap and parent review. This is a diagnostic constructor/capture-shape **inventory**, not completed escape analysis or an optimization/speedup result.

## Source revision and commits

Verified production/test revision: `8fcda7606c3b001e7fcdf97f5a9ad8afbb90fbd9` on `audit/compiler-c0-0fdae41e`, based on green master `0fdae41ea6fc38f8372c7805b7f30faa6858f5db`.

- `ce7c7140`: preserved C0 audit and narrowed design/addendum.
- `26c95a2e`: failing-first API, bounded graph/metadata/nonmutation/GC tests; isolated source provenance; actual native and runner-failure witnesses.
- `99bc8b57`: explicit bounded inventory implementation.
- `8fcda760`: separately authorized two-line repair of preexisting signed-shift UB in ordinary inliner branch encoding, plus regressions.

The final evidence-only commit adds this record and `compiler-c0-inventory-evidence.json`; it does not alter production or test files. No master modification, merge/rebase, push, held-stream import, or performance trial was performed.

## API contract and scope

`(compile/escape-report function &opt options)` is explicit only, available for finalized ordinary bytecode functions without native/AOT/PGO. It respects ASM sandbox permission. Options are nil/omitted or a bounded plain table/struct with own Boolean `:recurse`; fixed error messages do not format input values. Nil map values are absent keys in Bender semantics.

Schema v1 states inventory/not-performed. Every site remains unknown/not-analyzed, reuse false, dynamic weight nil. All MAKE kinds are inventoried, including unsupported categories and existing scratch with both destination roles. Captures/parameters are structural unknowns, not callgraph or retention summaries. Report data grants no runtime permission. No compile/lint signature, public C ABI, FuncDef metadata, lowering, optimizer hook, native guard or eligibility changes.

Global hard caps: 16 MiB **accounted requested payload**, 65536 admitted words, 16384 emitted function/site/edge entries, 4096 unique defs, 16384 edges, depth128, 65536 symbolmap entries, 256 bytes/name or source, 65536 aggregate diagnostic string bytes, 64 options buckets, 2097152 deterministic semantic work units. Allocator residency/RSS, existing input heap, and global GC bookkeeping are not a 16 MiB guarantee. Normal OOM is not promised recoverable. Identity lookup has separately bounded pointer-search/movement work; addresses never appear in output or determine semantic cutoffs.

Memory-valid supported compile/asm/unmarshal backing is required, not arbitrary forged C memory. Verifier outcome is partial structural validation; debug terminal rejection is separate. New child edges remain `:unreported` without numeric target until a function summary exists; all numeric edges resolve. No input hash/compare/tostring callbacks, optimizer rerun, bit clearing, or native revalidation/attachment occurs during reporting.

## Final gates on 8fcda760

### Normal build and full lane matrix

Evidence root: `tmp/c0-verification-8fcda760-20261111-171621/`.

- `make -j1 all`: exit0.
- `make -j1 test`: exit0; 143 discovered language scripts, 48 examples, existing stop gate. Some scripts self-skip or do not emit helper-suite finish markers; do not equate marker count with discovery count.
- `tools/check-lanes.py`: **579/579 passed**, zero failed cases/timeouts, lanes default/0/2. Each mode: 143 language scripts +48 examples +straggler +implicit exit =193.
- Inherited BENDER_/JANET_ settings cleared; private XDG/AOT roots. Normal PGO was enabled, with actual profile-merge evidence. No three-full-optimizer matrix: targeted real compiler-env optimize -1/0/1/2 tests instead.

Normal run has `run.json`, command-status files, full logs and checker `summary.json`/`trials.jsonl`. First-failure monitoring was enabled; no failure occurred.

### Fatal combined ASan+UBSan, restarted from generation

Evidence root: `tmp/c0-sanitizer-8fcda760-20261111-175116/`.

Exact flags: `-O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -mllvm -asan-stack=0`. `ASAN_OPTIONS=detect_leaks=0:abort_on_error=1`; `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

All **31 driver commands passed**:

- Fresh isolated current-source bootstrap/amalgamation/runtime generation.
- 12 focused language suites ×arena off/on =24 runs: compile, asm, marsh, debug, specials, fiber-capture, lazy, gc-env-queue, gc-stress, gc-minor, gc-slab-pages, compile-escape-report.
- C inventory contracts ×2; each runner additionally runs actual branch C regression, ordinary branch compile/execution fixture, and report language suite (65 assertions).
- Native off/on pair ×2 arenas =4 executable verdicts.
- Actual native-runner negative failure propagation ×2.

Recursive scan of **54 logs** found zero fatal sanitizer markers, not just zero exit statuses. Ten logs retain known `__asan_handle_no_return` fiber-stack warnings. Stack instrumentation was disabled as documented for this runtime, leak detection was off: this is not complete stack/leak/memory-safety certification. Fatal UBSan remained enabled; no suppression was added.

`run.json`, `records.json`, `summary.json`, `recursive-diagnostic-scan.json` and isolated `fixture/provenance.json` preserve commands, flags, compiler identity/version, source/generated hashes. Per-mode native provenance includes exact compile argv and binary SHA. CPATH/SDK/toolchain environment is explicitly **not hermetic**.

### Real native inventory witness

Existing numeric-sum fixture and existing emitter; no synthetic descriptor for the positive witness. In each arena:

- Macro-off: attachment0, entries0, useful ops0, result4950.
- Macro-on: real attached descriptor; before report entries1/useful ops302; after subsequent execution entries2/useful ops604; result4950.
- Immediate report-only semantic field/pointer/bytecode/constants/native association/cache generation/epoch/counter snapshots unchanged; execution mutations checked separately. Final completion verdict precedes counter/result assertions.

Stale descriptor/cache preservation is also covered by the independent C contracts, but is not substituted for the actual positive witness.

### Bytecode-image AOT report smoke

Evidence root: `tmp/c0-aot-8fcda760/`. VM, default-native-off bytecode-image build and image execution each exited0 with exact stdout `c0-image-report-parity\n`, including report schema/verdict/nonmutation/execution assertions.

The initial **evidence driver assertion** that both stderr streams must be empty failed: normal VM PGO emitted one exact expected `profile-merge: 29 rows -> <private cache>/... (run=29)` line. Image stderr was empty. Raw logs and `original-driver-assumption.json` preserve this failed assumption; it is not a production gate failure or globally silent claim. Parent authorized exact-line classification (additional unexpected diagnostics would reject).

A separately labeled pair executed the same existing VM/image with `BENDER_NO_PROFILE=1` in both runtime invocations, without rebuilding or altering full-suite PGO policy. Both emitted only the explicit marker and had empty stderr. This establishes no-auto-print only for those controls.

### Existing native closure focused smoke

Evidence root: `tmp/c0-closure-8fcda760/`. Existing `test/fixtures/native-closure.ben` and unchanged emitter generated reader ID2/live ID4; mutable closure remained excluded. Macro-off and macro-on harnesses included the exact verified sanitizer amalgamation with matching ABI flags, without touching the normal binary/archive.

- Both actual fixture completion markers/assertions passed and final exit0 was checked.
- Macro-off asserted inert registry and zero reader entries.
- Macro-on registered two real descriptors; existing live/detached distinct-instance entry-increment assertions passed, followed by positive entry **and useful-op** assertions for reader and live functions.
- Raw counter output is concatenated (`closure-counts6477734345`); it is retained, and **no exact split is inferred**. Positivity is established by executed assertions.
- No fatal sanitizer diagnostic. This is **source-eval with generated executors**, not full native-image validation or broader native continuation/eligibility certification.

## Failures and review history preserved

1. Initial missing API test failed before implementation. A guarded-eval binding lookup corrected an initial fixture lookup mistake; the corrected missing-API fixture still failed on the old binary.
2. Independent review found dangling numeric targets at mixed entry-budget exhaustion. Fixed explicit unreported edges; real16382-MAKE boundary, byte/work/path failures and universal numeric-edge resolution assertions pass.
3. Review required isolated source-dependent amalgamation freshness. Source/generated hash negatives reject stale manifests; selected prior roots fail rather than silently rebuild a measured archive.
4. Review found POSIX executable|tee status masking. Fixed direct checked execution then cat. Actual runner negative creates exit37 executable with a manifest-declared compiler wrapper in a copied root; exact37 and absence of later mode are asserted. It is runner evidence, not native correctness evidence.
5. Original combined sanitizer run on `99bc8b57` stopped at bytecode.c1733 signed negative shift. Same minimal compile-only fixture (no report invocation) failed on untouched master0fdae41e with matching compiler/flags. Preserved roots: `tmp/c0-sanitizer-99bc8b57-20261111-164017/`, `tmp/c0-ubsan-baseline-0fdae41e/isolated/`; case SHA `ffc9033b9ae74695017f92e3a6c14dd270b91d6762daaf0f311faa183b6b7fa1`. Authorized fix converts signed offset to uint32 **before** both8/16 shifts. Eligible callee<=40words/<=32slots bounds remap PCs<80; no arbitrary malformed-C assurance. Supplemental full signed16/24 field arithmetic is not giant-function coverage. All normal/sanitizer gates restarted on8fcda760.
6. Read-only generated-registry inspection hit a deploy-gate false positive. Agent stopped without retry/bypass/config change. User explicitly authorized dedicated read/search continuation; those tools completed inspection, gate stayed enabled, then separately approved local closure smoke ran. No deployment occurred.
7. A later compound artifact-hash/JSON-evidence operation was also denied by deploy-gate before execution. Agent stopped and preserved that failed attempt. User explicitly authorized dedicated read/write evidence packaging, separate transparent read-only hash commands, and an evidence-only local git commit. That alternative was followed; the denied compound command was not retried, no gate was disabled or changed, no deployment or remote push occurred.

## Tooling limitations and final stop

Ripwire pack/callers/impact/edit-check/situ/quality/testgate used. It reports structural floors with thousands of unindexed .ben files/historical generated-code blast entries; manual language/runtime gates are authoritative. New inventory helper complexity/test-oracle duplication notices were recorded and reviewed, not falsely called zero findings. Separate UB commit quality delta had zero gating findings; contract unchanged.

No allocation-saved, dynamic escape probability, finished analysis, kernel-count goal or speedup claim. Future sound may/CFG/alias/capture/retention analysis, reuse/lowering and native resumability remain separate roadmap work.

All raw local evidence remains in ignored tmp roots listed above. Committed JSON includes source and artifact hashes plus hashes of selected raw evidence; raw binaries/logs are not vendored. Parent reviews/integrates after the implementer STOP. No further tests or source changes are planned in this session.
