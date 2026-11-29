# AI-authored F7 first-step evidence

Implemented against b66bed192 in an isolated git-archive tree. Emission is default-off (`BENDER_NATIVE_TVEC=1` opts in). Per-access guards are intentional: design §5.2; hoisting and raw residency belong to §5.3 and are not implemented. Division is unchanged.

The design's illustrative public payload/type/load API does not exist at this revision. Per orchestrator direction, emitted executors call small exported support functions defined alongside the private tvec implementation. These reuse `tvec_fast.h` and therefore `tv_load`/`tv_try_store`, without duplicating conversion rules or exporting payload layout. This is a runtime helper-call lowering, not inlined payload loads in emitted C. The helper retains no pointer across calls, polls or exits. Failed probes leave output/target untouched and the unchanged opcode implementation takes its existing VM boundary. Store support includes the census commit-hook variant.

## Focused evidence

- Native-enabled ordinary build passed.
- `make NATIVE_EXECUTORS=1 test-callgraph-golden`: 492 cases byte-identical against HEAD, flag off.
- Separate baseline-tools vs working-tools `native.c` comparisons passed for all nine benchmarksgame programs: binary-trees, fannkuch, fasta, k-nucleotide, mandelbrot, nbody, regex-redux, revcomp, spectralnorm.
- Existing native-tvec five-executor differential passed exactly. VM-exit counts were 5,6,1,3,1 despite thousands of element accesses.
- Added `test/native-tvec-access.sh` and fixture cover all ten kinds, variable and immediate get/in/put, callable access, length, wrong types, invalid/fractional/NaN/infinite indices and stores, integer boundaries and full-width boxes. Native-on output matched ordinary VM byte-for-byte.
- Dot loop: 20000 iterations, two f64 reads each. Off: 40001 VM exits, i.e. 2/access iterations plus return. On: 1 exit (return), zero per iteration. Native entries off/on: 40102/102. Whole-fixture quick wall timings off/on: 0.44s/0.02s; **load/startup-caveated**, not a stable speedup claim.
- Mutation: existing `BENDER_TEST_TVEC_MUTANT` truncates fractional integer stores. Rebuilt with AddressSanitizer and this switch; both VM and native differential detected the semantic change (e.g. u8 0.5 changed exact-integer error to successful zero). Native mutant dot telemetry still proved execution (102 entries/1 exit). Native image manually linked with `-fsanitize=address -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_EXECUTORS`. ASan emitted its known stack-switch `__asan_handle_no_return` warning (sanitizers issue 189); no memory violation was reported. This mutation is semantic, so ASan itself is not expected to catch it.

No full test or executor suite was run. Independent review and runner gates remain required. Dedicated tvec opcodes do not exist in this revision; resolved `tvec/get`/`set` cfunctions remain VM calls. The native path covers existing generic element opcodes and callable reads only.
