# Durable native regression registrations

These registrations and the shared runner are AI-authored, implementing the
user's request to execute existing integrated regressions rather than only list
them. They make no optimization or asynchronous worker-completion claim.

## Captured-state executor (opt-in)

The AI-authored `make NATIVE_EXECUTORS=1 test-native-captured-state` gate
checks default-off generation, exact admission and mutation rejection, explicit
and lazy attachment, duplicate ambiguity, PC-specific forced exits, randomized
VM differential, and FASTA N=1000 output with 8,000 observed PC7 commits. It
is also included in `test-executors`. `executor-stats` retains its six fields;
when the feature is selected `executor-captured-stats` reports commits and
layout, pending, alias, and type/nonfinite guard refusals. This is a correctness
gate, not a benchmark or a performance claim. After building the runtime,
`sh test/suite-native-captured-state-matrix.sh` independently rebuilds and runs
the same differential under portable dispatch, non-NaN-boxed values and
ASan/UBSan with strict floating-point flags; it prints its evidence directory.

## Default tests

`make` remains build-only. `make test` preserves callback-refresh and lane-stop
registration, discovers `suite-native-pure-leaf-source.ben` (which imports the
unchanged source-byte/ID fixture), and runs `test-array-ensure`. The latter
compiles the existing bounded allocator/OOM fixture against the current
amalgamation with Make's compile/link flags and assertions enabled, plus the
inline small-array contract test (`test/c/test-array-inline.c`). It does not
build the inline8 or sanitizer matrix. The ordinary suite remains PGO-enabled;
focused test environment controls are not exported into it.

`make test` also discovers two AI-authored native linkage regressions:

- `suite-native-linked.ben` builds an `--aot --native` image whose kernel
  lives in an imported module. It requires that the linked kernel actually
  run (exact `native-linked ... calls=9 fallbacks=1` telemetry), through a
  module-internal caller, the import alias, a pre-captured value and a
  rebind. Stdout must be byte-identical to the interpreter. Refused kernel
  classes (array parameter, abort paths) must not be linked. See
  `docs/internals/native-linked-kernels.md`.
- The `Tier-A FP contraction` block in `suite-callgraph.ben` requires
  native `(mod x 0.1)` to equal the VM bit for bit with contraction
  disabled. On aarch64 it also checks that the fixture really separates
  fused from unfused evaluation.

## Focused POSIX CI targets

```sh
make CC=gcc CFLAGS='-O1 -g -ffp-contract=off' LDFLAGS='' test-native-pure-fallback
make CC=gcc CFLAGS='-O1 -g -ffp-contract=off' LDFLAGS='' test-native-length
```

The `test-native-regressions` CI job actually invokes both targets on Linux/GCC
and macOS/Clang. These are native host targets, not Windows, Meson, MinGW, or
cross-`RUN` coverage. Unsupported hosts/cross execution fail explicitly. The
LENGTH runner uses `src/conf/benderconf.h`; its Make target refuses an alternate
`BENDERCONF_HEADER`. No packages are installed by either runner.

`test-native-pure-fallback` first runs cheap Python runner-contract tests. Its
shared driver then uses current Make generation, not a copied historical
amalgamation. Cache, AOT, and temporary directories are private **before** the
first bootstrap. It compiles one runtime object and CLI for each native OFF/ON
ABI, reusing each object for originals, wrapper, profile, and owned fixtures.
All fixture/runtime translation units use the same configured `build/bender.h`,
internal headers, compiler flags, and mode override. The public header is
textually verified against `src/include/bender.h` with the selected configuration
inserted exactly as `tools/patch-header.ben` does. That transformation preserves
preprocessor conditionals; it does not bake the native macro. In current source,
`BenderVM.native_possible` in `state.h` is conditional on the macro, while public
native descriptor types are unconditional. A separate witness links against
each runtime and compares native mode, sizes of Bender/FuncDef/NativeCode/Fiber/VM,
and relevant member offsets. A configuration that redefines native OFF to ON
fails the preprocessor gate, rather than silently testing the wrong ABI.

The actual deterministic `tier-a-pure-fallback.py` producer runs once. Its exact
hinted first-line source and generated `n_guard_1_*` wrapper paths are returned
in JSON and passed directly to both modes. This generated CFunction guard and
source identity are independent of the optional native executor dispatch ABI;
no native executor descriptor is substituted. Membership generates its two-leaf
input once; rejections consume that producer's preserved full manifest. These
source/membership/type rejection cases are retained, not crash reproductions.
Optional JSON output arguments leave prior producer invocations valid.

Per native mode, the runtime fixtures cover:

- originals: context/VM/OS-thread isolation, retention, idempotence and refusal;
- actual generated wrapper: domain/arity/type/installer/callback/PC0 checks;
- profile: ordinary 500 calls, strict warm, and strict cold, each a new process;
- owned: FULL lazy, NARROW lazy, FULL preexisting, NARROW preexisting,
  NARROW preexisting-aged, FULL top-level, NARROW top-level.

All owned runs use arena=1 and separate processes for cached GC mode. FULL
unsets both scoped mode controls; NARROW sets FULLROOTS=0. Unused presence flags
are absent, not `0`. Exit 77 is a failure (topology unestablished), never PASS.
Top-level mixed-page coverage is not an unmixed-page topology proof. Existing
wrapper output mentioning `ev-thread passed` is **not** proof of asynchronous
worker completion: the fixture's multi-form evaluation limitation is unchanged.

Observer restoration is compiled once into its own runtime with
`BENDER_NATIVE_LEAF_OBSERVE_TEST`; neither mode CLI/production object links it.
The runner checks `nm` output for absence of the injection symbol in both normal
objects. No production Make rule enables the seam. Every compile/test error
stops the sequence; cheap contract tests exercise the actual runner entrypoint
with harmless subordinate exits 37 and 77 and check that later builds never
start. Artifacts and exact subprocess commands remain in the printed unique
output directory, including first failures.

`test-native-length` invokes the existing shell/N1 actual-emitter runner. Its
source provenance, native+census ABI, two emitted-C fixtures, tamper checks and
exit propagation remain in place. Make passes effective CFLAGS/LDFLAGS through
`N1_TEST_CFLAGS`/`N1_TEST_LDFLAGS`, recorded in existing provenance and used for
runtime/CLI/fixture compile-link. N1 explicitly enforces C/Python assertions and
initializes cache/AOT/TMP before C0 bootstrap. Its existing optional
`test/n1-runner-negative.py VERIFIED_SOURCE` checks tamper rejection and harmless
exit37 propagation without replaying malformed runtime inputs.

## Native executor per-op cost fixtures (NATIVE_EXECUTORS=1)

```sh
make NATIVE_EXECUTORS=1 test-native-op-cost
```

AI-authored. `test/suite-native-op-cost.sh` generates executor descriptors with
`BENDER_NATIVE_EXECUTORS=1` from `test/fixtures/native-op-cost.ben`, derives
`NXID_<function>` from the emitted manifest, and builds each C harness against
the current amalgamation under quantum budgets 1 and 2, portable dispatch, no
interpreter interrupt, default and default-off native modes, and ASan+UBSan
(`-mllvm -asan-stack=0` on clang; `ASAN_OPTIONS=detect_leaks=0:abort_on_error=1`,
`UBSAN_OPTIONS=halt_on_error=1`). Each function runs once with its descriptor
cleared (the VM is the oracle) and once natively; result or error text and the
interrupt PC trace must match. The runner is deliberately separate from the
`test-native-diff` target of the `agent/native-coverage-8a1d0d8c` branch. The
target is a prerequisite of `test-executors`, so `make NATIVE_EXECUTORS=1
test-executors` runs it.

**What fails before the change, and what does not.** Only the shape assertions
and the one `#error` reject pre-change emission; the behavioural cases below are
regression pins that also pass on the old code. Each bullet says which it is.

* `native-nanbox-inline.c`: the generated `native.c` must enable the
  static-inline NaN-box prelude (`nanbox-inline-prelude` in
  `tools/loop-executor.ben`) and every inline helper (`nx_nanbox_from_bits`,
  `_from_double`, `_from_pointer`, `_from_cpointer`, `_to_pointer`,
  `nx_checkint`) must return exactly the bits of the exported function it
  mirrors, over NaN payloads, signed zero, infinities, denormals, every type tag,
  aligned pointers and the int32 boundaries. The exported symbols are reached
  with the `(name)(args)` call form, which bypasses the redirecting macros.
  **Fail-before:** this is the only file whose own failure predates the change —
  `#error "generated native.c did not enable the inline NaN-box helpers"` (plus
  the two macro-redirection `#error`s) cannot compile against a `native.c`
  emitted by the pre-change emitter, which defines no prelude. The bit-exact
  sweep then verifies the new helpers; it would be vacuous without them.
* `native-telemetry-counters.c`: the executor telemetry counts into function
  locals flushed at every exit (`NX_FLUSH`). `sum-loop` with n iterations: one
  entry, n (or n-1) back-edges, one boundary exit, no fallback; an interrupted
  run equals the uninterrupted one plus exactly one replayed back-edge jump
  (tick, edge, entry) per interrupt; a failed number guard counts one fallback
  and the VM raises the identical error; with `-DBENDER_NATIVE_TELEMETRY=0`
  every counter stays zero while the descriptor still runs. The runner also
  fails if generated `native.c` still bumps a thread-local counter per op.
  Counter consumers are listed in `docs/internals/work-counters.md`.
  **Fail-before:** a regression pin only — the totals are contractually
  identical, so the count assertions pass on the old per-op thread-local code
  too. The suite's evidence is (a) the runner's shape grep for a per-op
  thread-local bump (`(nx_<id>_(ops|edges|...)\+\+)`), which the old generated C
  matches and the new C does not, and (b) the assertions then pin that the
  substitution preserved every total, including at interrupt exits. The
  telemetry-off branch reads the real per-definition totals (emitted
  unconditionally) rather than a memset snapshot, and proves the descriptor
  executed through the runtime's own telemetry-independent `native_vm_exits`
  counter.
* `native-call-ladder.c` (`fixtures/native-call-ladder.ben`): the executor's
  `call` op dispatches once on the callee's type tag instead of trying four
  helpers in sequence. The test (1) probes every helper (core predicate, FFI
  alias, buffer/push-string, container read) with a value of every Bender type
  and fails if a helper accepts a type outside its class (the dispatch is only
  equivalent while the helpers are mutually exclusive), and (2) runs one loop
  per callee class natively and in the VM with identical results, errors and
  quantum-interrupt PC traces, i.e. exactly one poll per call on every path;
  container and push-string cases must show zero `JOP_CALL` VM exits, and
  Bender-function and foreign-cfunction calls one exit per iteration. The runner
  also fails if the legacy sequential ladder is still emitted.
  **Fail-before:** parts (1) and (2) are regression pins that also pass on the
  sequential-ladder code; part (1) encodes the precondition the one-shot
  dispatch relies on rather than a difference in behaviour. The evidence is the
  runner's shape greps — `switch (bender_type(nxcallee_))` must be present, its
  count must equal the `bender_native_alias_cfun` call count, and the legacy
  `{ Bender nxpred_;` sequential ladder must be absent.
## Native executor differential fixtures (NATIVE_EXECUTORS=1)

```sh
make NATIVE_EXECUTORS=1 test-native-diff     # also a prerequisite of test-executors
```

AI-authored. `test/suite-native-diff.sh` generates executor descriptors with
`BENDER_NATIVE_EXECUTORS=1`, derives `NXID_<function>` from the emitted
manifest, and builds each C harness (`test/native-*.c`, helpers in
`test/native-diff-harness.h`) against the current amalgamation under quantum
budgets 1 and 2, portable dispatch, no interpreter interrupt, default and
default-off native modes, and ASan+UBSan (`-mllvm -asan-stack=0` on clang;
`ASAN_OPTIONS=detect_leaks=0:abort_on_error=1`, `UBSAN_OPTIONS=halt_on_error=1`).
Each harness runs the same function once with the descriptor cleared (the VM
is the oracle) and once with it registered, then compares result or error
text, the interrupt PC trace, and assertions on the native entry counter and
`bender_native_exit_stat`, so a fast path that silently reverts to a VM exit
fails the test.

* `native-identity-key.c` (`fixtures/native-identity-key.ben`): table `get`,
  table `(receiver key)` and struct `(receiver key)` with array, buffer, table,
  function, cfunction, fiber and pointer keys (hit, miss, prototype hit), zero
  `JOP_GET`/`JOP_CALL` exits for those, and no abstract hash/compare hook;
  tuple and abstract keys must still exit with identical results and hook
  counts.

* `native-puti.c` (`fixtures/native-puti.ben`): `puti` (put with an unsigned
  8-bit constant index) on arrays (in range, index 255, growth), buffers
  (in range, `& 0xFF` value, zero-fill growth, non-integer value), tables
  (existing key natively; insertion, prototype-only key and nil removal exit),
  an abstract setter (exactly-once calls), error receivers (number, tuple,
  abstract without setter), and GC-barrier accounting: every case requires identical
  `BENDER_NATIVE_STAT_BARRIER_CALLS` deltas in the VM and native runs. In-range
  immediate array overwrites (nil, boolean, number, cfunction and pointer) require
  zero barrier calls by default and with `BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=0` (the barrier returns before any effect for them; Phase 3h made this the default in the VM and native code alike), and one full barrier call per store with the diagnostic arm `BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1`. The explicit heap-value case requires exactly one
  `bender_gc_barrier` per native array store. A young-object survival check follows as a smoke
  test only: the collector marks promoted pages dirty at promotion and clears
  the flag only at a major that also resets ages, so `bender_collect_minor()`
  cannot distinguish a missing barrier by survival. In-range
  stores must show zero `JOP_PUT_INDEX` exits; every other case must exit
  before mutating so the VM performs it once.

* `native-predicate-polls.c` (`fixtures/native-predicate-polls.ben`):
  AI-authored. The core-predicate fast path's interrupt polls. It measures
  each boot predicate's VM polls per call (2 for the 13 whose body calls
  `type`, 1 for `nil?`, `empty?`, `truthy?`, `true?`, `false?`), then runs
  constant-callee and slot-callee predicate loops natively and in the VM
  under per-resume budgets 1-8, 11 and the build's own (via
  `bender_vm.quantum_inherit`), comparing results, interrupt counts and the
  (function, PC) of every interrupt; budget 2 must produce interrupts inside
  a predicate's body. Without a quantum the native runs must make no
  interpreted Bender-function call (the fast path ran) except one per
  `type`-based predicate call on an abstract value: `(type x)` of an
  abstract is its type's name, so those calls are left to the VM; the
  harness passes abstracts whose types are named `number` and `table`.
  The fixture runs twice, the second time with `BENDER_CODEGEN_SUPEROPS=0`
  (push + `JOP_CALL` sites instead of `call1`). **Fail-before:** on
  1f2e9f47 budget 2 interrupts in `number?` at PC 1 in the VM and at the
  caller's call PC natively (279 vs 278 interrupts); without the abstract
  guard the abstract run returns 777 natively vs 785 in the VM.
  Known limit: each predicate's poll count is derived once at registration,
  so a breakpoint or trace set later on a core predicate is still skipped
  by the fast path, as it was before poll accounting.

The CI `test-native-regressions` job invokes the target on Linux and macOS.

## Specialized tests, not the default matrix

`test/inline8-focused.py prepare OUT` and `focused OUT` remain the explicit full
inline8 correctness/sanitizer matrix; `measure` is a private benchmark and is
not registered as a regression. The current specialized script hardcodes `cc`
and LLVM's `-mllvm -asan-stack=0`, and disables leak detection for its historical
stack/runtime constraints. Do **not** run it as a generic GCC/Linux sanitizer
job. Use a supported matching Clang/runtime setup and record these exclusions;
its opt-in ownership coverage is not implied by the default inline8 `.ben`
suite. No new blanket sanitizer CI matrix is added here. A separately authorized
focused sanitizer invocation must pass compatible flags to both compilation and
linking, preserve fatal failures, and report platform-specific exclusions.

## Private imported functions attach executors (NATIVE_EXECUTORS=1)

```sh
make NATIVE_EXECUTORS=1 test-native-private-registration
```

AI-authored. `test/suite-native-private-registration.sh` builds an executor
image from `test/fixtures/native-private-main.ben`, which imports only the
public `run` of `native-private-lib.ben`; the hot loop lives in the private
(`defn-`) function `pv-spin`. The one-thunk analysis copy of a module compiles
cross-form references as environment captures, so its bytecode differs from
the live function's. The descriptor must come from the REAL loaded function
(`register-real-import-functions` in `tools/callgraph.ben`), which now also
registers private functions regardless of `:only`. The runner reads
`pv-spin`'s manifest id, runs the image with `PRIVATE_EXECUTOR_ID`, and the
fixture asserts that executor's entry and native-op counters are non-zero; the
printed result must equal the interpreter's. **Fail-before:** without the
registration change the descriptor is built from the analysis copy, never
attaches, and the entry counter stays 0. Executors emit shift ops but runtime
attachment refuses them, so the fixture's loop avoids shifts and immediate
bitwise forms (`bandim`), which executors do not admit.

## Native test targets rebuild the runtime in the requested mode

AI-authored. `test-executors`, `test-native-op-cost`, `test-native-diff`,
`test-native-private-registration`, `test-native-registry-overflow` and
`test-forced-quantum` depend on `build/bender`, `build/libbender.a` and
`build/bender.h` (the Makefile's `NATIVE_TEST_RUNTIME`), so
`make NATIVE_EXECUTORS=1 <target>` builds those products natively even from a
fresh tree or a tree last built plain. The archive also depends on
`build/.native-executors-mode`, and the stamp recipe waits one second when it
replaces a different recorded mode: make 3.81 compares whole-second mtimes, so
without the wait a switch right after a build leaves old-mode objects looking
current. `test/native-executor-build-mode.sh` (`make test-build-mode`) checks the
prerequisites and the `CC='$(HOSTCC)'` recipes of these targets, rebuilds a stale
plain tree through a bare native target, and switches mode with every product
stamped at the current instant.

## Descriptor registry overflow counter (NATIVE_EXECUTORS=1)

```sh
make NATIVE_EXECUTORS=1 test-native-registry-overflow
```

AI-authored. `test/c/test-native-registry-overflow.c` publishes synthetic
zero-length descriptors through `bender_native_registry_add` until the
process-wide registry is full, then checks that every refused add increments
`BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS` (also `executor-global-stats` index
10), that the registry does not grow, and that the one-time stderr warning is
printed once. It discovers the capacity from `bender_native_registry_count`
rather than hard-coding 4096, and compiles/links with the Makefile's
`BUILD_CFLAGS`/`LDFLAGS`/`CLIBS`. It is a prerequisite of `test-executors`.

## Installed AOT tools

```sh
make test-install-aot
```

AI-authored. `test/install-aot-tools.sh` runs `make install` into a private
`PREFIX` (with `LDCONFIG=` so the system linker cache is never touched). It
checks that every `(import ./x)` of the installed tools, every tool name that
`boot.ben` spawns or runs through `aot-run-tool`/`aot-tools-dir`, and every file
a tool slurps by name is installed, then builds, runs and compares a tiny
`--aot --native` program from outside the repository: once with `BENDER_TOOLS`
unset (found under `<prefix>/lib/bender/tools`; skipped if a system-wide tools
directory would satisfy the fallback) and once with `BENDER_TOOLS` set. The
target is in CI but not in `make test`. `make -n test-install-aot` still
executes the recipe, because the line mentions `$(MAKE)`.

## NaN constants and float-cast-overflow

The NaN cases at the end of `test/suite-compile.ben` pin that a NaN number
constant compiles to a constant-pool load whose value stays NaN. The defect they
guard (an undefined float-to-int32 cast in `benderc_loadconst`) is only
observable with clang's `-fsanitize=float-cast-overflow`; gcc's
`-fsanitize=undefined` does not include it, and UBSan recovers by default. The
`test-native-regressions` CI job therefore has a macOS/clang step that rebuilds
`build/bender` with `-fsanitize=float-cast-overflow -fno-sanitize-recover=all`
and runs `suite-compile`. Elsewhere the cases are a behavioural regression pin.
