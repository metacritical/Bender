# G0a verification

Base 279a20e6, branch feat/g0a-scratch, implementation 6636843d.
All work is in tmp/wt-g0a; master untouched. Source fixture/design history:
8dcc1450 failing-first allocation probe and design;
6636843d implementation;
02ffb3c0 adversarial tostring fixture;
6185e930 remove masking of the pre-existing legacy callback hazard;
4202e44d repeatable fixture runner;
9d35fe53 debug-only file diagnostics plus sequential benchmark driver.

- `make`: exit 0. Probe build uses explicit `CFLAGS='-O2 -g -DBENDER_ALLOC_COUNT'`.
  Shipping CFLAGS unchanged; normal build restored explicitly after counts,
  forced object rebuild with `-W build/c/bender.c -W build/c/shell.c`.
- Affected string/corelib/value/pp/compile/marsh/native-string suites with
  BENDER_LANES unset/0/2: 21/21 exit 0, 515 assertions per mode (1545 total).
- Full clean-environment `make test`: exit 0, 128 suite summaries, 6504 tests,
  zero skipped, examples loop complete. Cache `tmp/g0a/full/xdg`.
  First attempt mistakenly set BENDER_NO_PROFILE=1 and failed an AOT profile
  assertion; rejected as setup error. Intermediate retry cancelled to avoid
  fixed /tmp AOT path collisions with check-lanes. Final run used `env -i`
  with only PATH/HOME/XDG_CACHE_HOME preserved.
- `python3 tools/check-lanes.py --output build/lane-g0a-20261110-080819`:
  549/549 cases pass, 183 each unset/0/2, no timeouts/failures. Suite assertion
  totals 6504/6504/6485 (lane-dependent skipped/conditional assertions).
- All 15 `test/suite-gc*.ben` suites with BENDER_GC_VERIFY=1 and
  BENDER_GC_ARENA=0/1: 30/30 exit 0.
- `tools/asan-arena.sh suite-string suite-corelib suite-value suite-pp
  suite-native-string`: string/corelib/value/pp pass 8/8 runs; native-string
  initially failed AOT link because the ASan archive needs the sanitizer
  runtime. Retry with CC wrapper `exec cc -fsanitize=address "$@"` passes
  native-string arena 0/1, 8 assertions each. Total 10/10 suite runs pass.
  ASan recipe: -O1 -g -fsanitize=address -fno-omit-frame-pointer
  -mllvm -asan-stack=0, LDFLAGS -rdynamic -fsanitize=address,
  ASAN_OPTIONS=detect_leaks=0. Heap/global instrumentation remains enabled;
  stack instrumentation disabled for native fiber context switches.
- Adversarial C fixture also passes ASan arena 0/1: nesting, growth,
  collection mid-borrow, 20 tostring panics then successful reuse, yielded
  tostring plus interleaved other-fiber work, retained result after GC.
- Allocation fixture passes enabled and exact old-path control. Old code
  fails new expectation exit 134 (2000 births vs expected 1000). After:
  string/describe/format 1000 births and zero temp buffers per 1000 calls;
  warmed symbol/keyword zero births. Off: original 2000/2000/1000/1000/2000
  births, 1000 temporary buffer births at every one of five sites.
- Extra GC C fixtures: scoped-stale-stamp passes all 30 work minors; strict
  diagnostic cache passes initialization/reinitialization. Internal fixtures
  must compile with the same ALLOC_COUNT ABI switch as the probed archive.
- ripwire quality-delta: zero gating regressions, eight minor additions from
  initialization, teardown and debug counters. Broad C callgraph test-gate
  includes unmodelled/dynamic edges; not claimed as exhaustive proof.

## Separate legacy C API hazard

`BENDER_SCRATCH_BUFFERS=0 tmp/g0a/test-reentry` segfaults (139): a native
abstract tostring callback appends, explicitly calls bender_collect(), then
appends again. Legacy constructor's GC destination is unrooted. Ordinary
Janet-only code cannot install such a C callback; built-ins do not force
collection there. No fixture root masks it. Not fixed because fallback must
be the exact old path. Full notes: docs/internals/g0a-scratch.md.
