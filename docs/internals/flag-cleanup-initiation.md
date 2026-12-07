# Flag cleanup: initiation brief for a fresh session

AI-authored, written under the user's direction (2026-12-05). This is a TODO plus a self-contained
brief: load it in a fresh session and work through it.

## The user's rule

Bender should be **automatic**: the compiler and runtime decide. Users should not need flags. Every
user-facing switch must be documented and understood, so **fewer flags is better**. Prefer
default-on features with automatic policies. Diagnostic knobs, if needed at all, stay internal and
undocumented. (Stated 2026-12-05 about quantum preemption, which must arm itself only when there is
contention, with no flag.)

## The problem

A snapshot taken on 2026-12-05 found **137 distinct `BENDER_*` environment variables**:

- 85 are read by the C runtime (`getenv`);
- 61 are read by the Bender tools and boot code (`os/getenv`), with some overlap;
- 54 of them are `BENDER_NATIVE_*`.

Many are leftovers from A/B experiments, or switches for features that are now proven and on by
default. The appendix holds the snapshot; regenerate it, because it may be stale.

## Goal

Remove or automate as many flags as possible without losing behaviour or testability. Target: the
only user-facing variables left are the few that real users need, each documented in one place,
`docs/environment.md`.

## Method

### 1. Inventory: regenerate, do not trust the snapshot

```
grep -rhoE 'getenv\("BENDER_[A-Z0-9_]+"' src | sort -u
grep -rhoE 'os/getenv "BENDER_[A-Z0-9_]+"' tools src/boot | sort -u
```

Also look for indirect reads: names built from variables, `(dyn ...)` lookups, Makefile and
`meson_options` variables, and the test scripts that set them.

### 2. Purpose

For each flag, find:

- every read site and what it gates;
- every place that sets it (tests, benchmark scripts, docs, CI);
- the default;
- the commit that introduced it (`git log -S'<NAME>'`) and why.

### 3. Classify each flag

| Class | Meaning | Action |
|---|---|---|
| **Remove** | The feature is proven and default-on; the switch was only for A/B tests | Delete the switch. Tests that need the old path use a second build or a private hook. |
| **Automate** | The right value can be decided by the system (e.g. quantum on only under contention; profile collection that does not disable native tiers) | Implement the policy, then delete the flag. |
| **Internal** | A real diagnostic or test hook (tracing, telemetry, fault injection) | Keep, rename into one namespace (e.g. `BENDER_DEBUG_*`), keep undocumented for users, and list it in an internal doc. |
| **User** | A genuine user need (e.g. a custom tools path, a thread-count override) | Keep, and document it in `docs/environment.md`. |

### 4. Change safely, one family at a time

Work through one flag family per commit or PR (NATIVE, GC, P2/INBOX, PROFILE, SCHED/QUANTUM, and so
on), and update every script and test that sets those flags. Gates for each family:

- `make test` and `make test-callgraph-golden`;
- the AOT eight-row suite: check lines and print bytes identical, with no timing regression;
- `test/suite-native-executor.sh`;
- an independent review for anything touching the VM, GC, scheduler or native code generation.

### 5. Record everything

Record each decision in the table below, filling in the Purpose, Class and Decision columns.

## Known high-value targets (from the 2026-12-05 session)

- **`BENDER_NO_PROFILE`.** An AOT image's first run collects auto-PGO data and sets
  `profile_table`, which disables every native tier for that run. Benchmarks and users must
  currently know to set this flag. **Automate:** make profile collection coexist with native code,
  so the first run is fast with no flag.
- **`BENDER_TIMESLICE` / `BENDER_QUANTUM_*` / `BENDER_QUANTUM_REFILL`.** Replace these with
  automatic contention-armed quantum preemption: dormant while the VM has one runnable task and
  nothing pending; armed by task spawn, scheduling, timers, listeners, inbox, or a cross-thread
  message (via an atomic that polls already read). Keep at most an internal override.
- **`BENDER_NATIVE_RECURSIVE`, `BENDER_NATIVE_LOOP_STRIP`, `…_ARRAYS`, `…_LOG`,
  `BENDER_NATIVE_TVEC`.** These features are default-on or should be. Remove the switches, and turn
  the log switches into internal debug output.
- **`BENDER_NATIVE_EXECUTORS` and the `NATIVE_EXECUTORS=1` build flag.** Done (AI-authored,
  2026-12-06, branch `perf/p3-native-default`): see "Native executors by default" below.
- **`BENDER_SCHED_FAIRTICK`, `BENDER_ROOT_TURN_REUSE`, `BENDER_LANES`, `BENDER_JIT`.** Check which
  are still needed.

## Rules for the session doing this

- Do not change program semantics. A flag that changes semantics must become automatic with a
  proof, or stay with documentation.
- Keep the existing test coverage of both paths, via builds or private hooks, until the old path is
  deleted.
- Label all work AI-authored. Commit on a branch, and merge after review.
- Machine: 16 GB RAM, so run one heavy job at a time.
- Shell quirks: `cd` is unreliable; use absolute paths, `git -C` and `make -C`. Start each command
  with `true;`.

## Appendix: snapshot of `BENDER_*` variables (2026-12-05; regenerate before use)

| Flag | Read by | Purpose | Class | Decision |
|---|---|---|---|---|
| `BENDER_ABSTRACT_CTL_INIT` | C runtime | | | |
| `BENDER_ALLOC_COUNT` | C runtime | | | |
| `BENDER_ALLOC_COUNT_OUT` | C runtime | | | |
| `BENDER_ARRAY_CELLS` | C runtime | | | |
| `BENDER_ARRAY_CELLS_DEBUG` | C runtime | | | |
| `BENDER_ARRAY_INLINE8` | C runtime | | | |
| `BENDER_AUTO_PGO_ACTIVE` | C runtime | | | |
| `BENDER_AUTO_PGO_MIN_CALLS` | C runtime | | | |
| `BENDER_CALL_DEBUG` | tools | | | |
| `BENDER_CODEGEN_COALESCE` | C runtime | | | |
| `BENDER_CODEGEN_LEGACY` | C runtime | | | |
| `BENDER_CODEGEN_SUPEROPS` | C runtime | | | |
| `BENDER_CODEGEN_TYPED_NUM` | C runtime | | | |
| `BENDER_CODE_CACHE` | C runtime | | | |
| `BENDER_COMPILE_TRACE` | C runtime | | | |
| `BENDER_EXECUTOR_EDGE_MIN_CALLS` | tools | | | |
| `BENDER_EXECUTOR_LEAF_MIN_CALLS` | tools | | | |
| `BENDER_EXEC_DEBUG` | tools | | | |
| `BENDER_FIBER_STACK_CACHE` | C runtime | | | |
| `BENDER_FULL_TEARDOWN` | C runtime | | | |
| `BENDER_GC_ARENA` | C runtime | | | |
| `BENDER_GC_ARENA_HOT` | C runtime | | | |
| `BENDER_GC_ARENA_TEARDOWN` | C runtime | | | |
| `BENDER_GC_ARENA_TRIM` | C runtime | | | |
| `BENDER_GC_ARENA_TRIM_METHOD` | C runtime | | | |
| `BENDER_GC_ATTACH_BYTES` | C runtime | | | |
| `BENDER_GC_DIAG_LOG` | C runtime | | | |
| `BENDER_GC_LAZY_ATTACH` | C runtime | | | |
| `BENDER_GC_PRESSURE_ORACLE` | C runtime | | | |
| `BENDER_GC_SCOPED_FULLROOTS` | C runtime | | | |
| `BENDER_GC_SCOPED_MODE` | C runtime | | | |
| `BENDER_GC_STAMP_LOG` | C runtime | | | |
| `BENDER_GC_SWEEP_PAGE_COUNT` | C runtime | | | |
| `BENDER_HASHSEED` | C runtime | | | |
| `BENDER_HEAP_VERIFY` | C runtime | | | |
| `BENDER_HISTFILE` | C runtime | | | |
| `BENDER_INBOX_BUILD_BOUND` | C runtime | | | |
| `BENDER_INBOX_DEBUG_PANIC` | C runtime | | | |
| `BENDER_INBOX_RARE_GUARD` | C runtime | | | |
| `BENDER_INBOX_ROOT_FIX` | C runtime | | | |
| `BENDER_INBOX_SLOTS_GROW` | C runtime | | | |
| `BENDER_INBOX_STOP_PACE` | C runtime | | | |
| `BENDER_INLINE_DEBUG` | tools | | | |
| `BENDER_JIT` | C runtime | | | |
| `BENDER_JIT_REPORT` | C runtime | | | |
| `BENDER_LANES` | C runtime | | | |
| `BENDER_LANE_PAGES` | C runtime | | | |
| `BENDER_NATIVE_ARRAY_AFFINE` | tools | | | |
| `BENDER_NATIVE_ARRAY_CLIP` | tools | | | |
| `BENDER_NATIVE_ARRAY_READ` | tools | | | |
| `BENDER_NATIVE_ARRAY_REGIONS` | tools | | | |
| `BENDER_NATIVE_ARRAY_SCAN_C_BATCH` | tools | | | |
| `BENDER_NATIVE_CAPTURED_STATE_LEAF` | tools | | | |
| `BENDER_NATIVE_DIVIDE` | C+tools | | | |
| `BENDER_NATIVE_EQ_IDENTITY` | tools | | | |
| `BENDER_NATIVE_EXECUTORS` | tools | Emit the full executor tier | Internal (opt-out) | Done: full tier is the `--native` default; `=0` is an emergency opt-out only. |
| `BENDER_NATIVE_FIELD_HINT` | tools | | | |
| `BENDER_NATIVE_FILL_PRIMITIVES` | tools | | | |
| `BENDER_NATIVE_FORCE_DEOPT` | C runtime | | | |
| `BENDER_NATIVE_FORMAT_FUSION` | tools | | | |
| `BENDER_NATIVE_KNOWN_CALL` | tools | | | |
| `BENDER_NATIVE_LOOP_STRIP` | tools | | | |
| `BENDER_NATIVE_LOOP_STRIP_ARRAYS` | tools | | | |
| `BENDER_NATIVE_LOOP_STRIP_LOG` | tools | | | |
| `BENDER_NATIVE_MAIN_CFUN` | C+tools | | | |
| `BENDER_NATIVE_MAIN_DIV` | tools | | | |
| `BENDER_NATIVE_MAIN_REGION` | C+tools | | | |
| `BENDER_NATIVE_MAIN_REGION_V2` | C+tools | | | |
| `BENDER_NATIVE_MANDEL_REGION` | tools | | | |
| `BENDER_NATIVE_NO_CONTINUATION` | C runtime | | | |
| `BENDER_NATIVE_NUMERIC_LOOP` | tools | | | |
| `BENDER_NATIVE_PC0_ENTRY` | tools | | | |
| `BENDER_NATIVE_POLL_VISIBLE` | tools | | | |
| `BENDER_NATIVE_PRIVATE_CALLS` | C+tools | | | |
| `BENDER_NATIVE_PRIVATE_PROOF_REUSE` | C runtime | | | |
| `BENDER_NATIVE_RECURSIVE` | tools | | | |
| `BENDER_NATIVE_RECURSIVE_REPORT` | tools | | | |
| `BENDER_NATIVE_REGION_ARG_BOUND` | tools | | | |
| `BENDER_NATIVE_REGION_PROOF` | tools | | | |
| `BENDER_NATIVE_REGION_PUBLISH` | tools | | | |
| `BENDER_NATIVE_S1A` | C+tools | | | |
| `BENDER_NATIVE_S1B` | C+tools | | | |
| `BENDER_NATIVE_S3LITE` | C+tools | | | |
| `BENDER_NATIVE_S4` | C+tools | | | |
| `BENDER_NATIVE_S4_CFUN` | tools | | | |
| `BENDER_NATIVE_S4_MIN_CALLS` | tools | | | |
| `BENDER_NATIVE_SCALAR_LOOP` | tools | | | |
| `BENDER_NATIVE_SCALAR_LOOP_TAIL` | tools | | | |
| `BENDER_NATIVE_SCALAR_RANGE` | tools | | | |
| `BENDER_NATIVE_SCALAR_STRIPS` | tools | | | |
| `BENDER_NATIVE_SCALAR_WRITE_TAGS` | tools | | | |
| `BENDER_NATIVE_STRICT_DIV` | (removed) | | | Removed in Phase 3g; see the `BENDER_NATIVE_*` inventory below. |
| `BENDER_NATIVE_TUPLE_DOT` | tools | | | |
| `BENDER_NATIVE_TUPLE_READ` | tools | | | |
| `BENDER_NATIVE_TVEC` | tools | | | |
| `BENDER_NATIVE_TVEC_HOIST` | tools | | | |
| `BENDER_NATIVE_TVEC_REGION` | tools | | | |
| `BENDER_NATIVE_TVEC_REGION_BOUNDS` | tools | | | |
| `BENDER_NATIVE_TVEC_REGION_DIV` | tools | | | |
| `BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE` | tools | | | |
| `BENDER_NATIVE_TVEC_STRIPS` | tools | | | |
| `BENDER_NURSERY` | C runtime | | | |
| `BENDER_NURSERY_CAP` | C runtime | | | |
| `BENDER_NURSERY_COUNT` | C runtime | | | |
| `BENDER_NURSERY_UNLISTED` | C runtime | | | |
| `BENDER_P2_INBOX` | C runtime | | | |
| `BENDER_P2_INBOX_RECHECK` | C runtime | | | |
| `BENDER_P2_MAILBOX` | C runtime | | | |
| `BENDER_P2_PARKROOT` | C runtime | | | |
| `BENDER_P2_PARK_UNLINK` | C runtime | | | |
| `BENDER_P2_RECVFAST` | C runtime | | | |
| `BENDER_P2_SELF_FIFO` | C runtime | | | |
| `BENDER_P2_WAKE` | C runtime | | | |
| `BENDER_PGO_FAIL_BEFORE_MANIFEST` | tools | | | |
| `BENDER_PROFILE_DEF_FLUSH` | C runtime | | | |
| `BENDER_PROFILE_OUT` | C runtime | | | |
| `BENDER_PROFILE_STATS` | C runtime | | | |
| `BENDER_PROFILE_STOP_SUSPENDED` | C runtime | | | |
| `BENDER_PROFILE_WEAK_FUNC` | C runtime | | | |
| `BENDER_QUANTUM_CHARGE_NESTED` | C runtime | | | |
| `BENDER_QUANTUM_REFILL` | C runtime | A/B switch for the uncontested refill | Internal | Done (AI-authored, `quantum-automatic.md`): sole tasks now run dormant; kept only as an undocumented test hook for the refill differential suites. |
| `BENDER_ROOT_TURN_REUSE` | C runtime | | | |
| `BENDER_SCHED_FAIRTICK` | C runtime | | | |
| `BENDER_SCHED_RUNNEXT` | C runtime | | | |
| `BENDER_SCHED_RUNNEXT_CAP` | C runtime | | | |
| `BENDER_SCRATCH_BUFFERS` | C runtime | | | |
| `BENDER_SEED_DEBUG` | tools | | | |
| `BENDER_SHAPE_REPORT` | tools | | | |
| `BENDER_SHARED_STACKS` | C runtime | | | |
| `BENDER_SPAWN_BATCH` | C runtime | | | |
| `BENDER_STOP_TRACE` | C runtime | | | |
| `BENDER_TEARDOWN_TRACE` | C runtime | | | |
| `BENDER_TIMESLICE` | C runtime | Turn quanta off | User (compat) | Kept as an override only; quanta are now dormant automatically while a VM is uncontested (`quantum-automatic.md`). |
| `BENDER_TINYCC_LIB` | tools | | | |
| `BENDER_TOOLS` | tools | | | |
| `BENDER_TRACE_STRICT` | C runtime | | | |
| `BENDER_TTFX_SITE_PROFILE` | C runtime | | | |

## Native executors by default (2026-12-06, AI-authored)

`make` with no variables and `bender --aot X.ben --native` with no environment now give the full native tier.

- **Runtime.** `src/include/bender.h` defines `BENDER_NATIVE_EXECUTORS` on 64-bit little-endian POSIX hosts with
  GCC or clang (not Plan 9, Windows or Cygwin, whose registry backend is unvalidated); elsewhere the tier is
  inert. `-DBENDER_NO_NATIVE_EXECUTORS` opts out (`make NATIVE_EXECUTORS=0`, meson `-Dnative_executors=false`).
- **The interpreter keeps an executor-free VM.** Compiled-in executor support costs the bytecode VM 10-18% on
  scalar code even when nothing is attached (perf.ben interp, `--no-jit`, median of 3: fib 0.426 -> 0.469 ms,
  pi_sum 36.4 -> 43.2 ms, mandel 0.352 -> 0.388 ms, quicksort 1.62 -> 1.81 ms). Shrinking the inline per-dispatch
  slow path (out-of-line helper, shared label, dispatch-table swap) did not recover it: clang then tail-merges
  run_vm's computed-goto dispatch. So the default make mode builds the amalgamation twice: `build/bender.o`
  (with the tier) for `build/libbender.a`/`.so`, which `--native` images and embedders link, and
  `build/bender-vm.o` (`-DBENDER_NO_NATIVE_EXECUTORS`) for the CLI `build/bender` and `build/libbender-vm.a`,
  which plain (non `--native`) AOT images link. `make NATIVE_EXECUTORS=1` puts the tier in the CLI too
  (in-process native tests, linalg's precompiled kernels in the interpreter). Removing the per-dispatch cost
  from run_vm would let the two halves merge.
- **Emission.** `tools/callgraph-executors.ben` no longer needs `BENDER_NATIVE_EXECUTORS=1`: the full tier (and
  the S4 specialised leaves, still profile-gated) is on unless the variable is `0`. `--native-fib-frame` likewise
  only refuses `=0`. No sub-tier was gated on `BENDER_NATIVE_EXECUTORS` for being unsafe; the opt-ins below are
  independent switches and are unchanged.
- **Benchmarks.** `bench/micro/panel` and `bench/micro/extended` no longer set either flag.

### Inventory: `BENDER_NATIVE_*` / `BENDER_EXECUTOR_*` emission switches in `tools/` (2026-12-06)

Read at AOT emission (`os/getenv` in the tools). Default is what a plain `--native` build does. None was changed
by this task. "Opt-in" switches emit nothing new unless set; each needs its own differential and golden-refresh
work before it can become a default.

| Switch | Read in | Default | Recommendation |
|---|---|---|---|
| `BENDER_NATIVE_EXECUTORS` | callgraph-executors, callgraph-cli, boot.ben | on (`=0` opts out) | Keep only as an emergency opt-out; drop once no test uses it. |
| `BENDER_NATIVE_ARRAY_REGIONS` | callgraph-executors | on, macOS arm64 only | Remove the switch; porting the region tier off arm64 macOS is separate work. |
| `BENDER_NATIVE_ARRAY_AFFINE`, `..._ARRAY_CLIP`, `..._FILL_PRIMITIVES` | callgraph-executors, native-array-clip | on (region hosts) | Already default; remove the kill switches. |
| `BENDER_NATIVE_ARRAY_READ` | loop-executor-call | on | Already default; remove (callgraph-golden pins it to 0, so update that first). |
| `BENDER_NATIVE_S1A`, `..._S1B`, `..._S3LITE`, `..._FIELD_HINT`, `..._EQ_IDENTITY` | loop-executor | on | Already default; remove. |
| `BENDER_NATIVE_S4`, `..._S4_CFUN` | callgraph-executors, loop-executor-call | on (needs a profile) | Already default; remove. `BENDER_NATIVE_S4_MIN_CALLS` (threshold) can stay internal. |
| `BENDER_NATIVE_SCALAR_STRIPS`, `..._LOOP_STRIP`, `..._LOOP_STRIP_ARRAYS` | loop-executor, native-loop-strip-plan | on | Already default; remove. `..._LOOP_STRIP_LOG` becomes internal debug output. |
| `BENDER_NATIVE_RECURSIVE` | callgraph-native-lib | on (`=1` also prints skip reasons) | Remove the switch; move the skip report to a debug variable. |
| `BENDER_NATIVE_TUPLE_READ`, `..._TUPLE_DOT` | loop-executor, jit-executor-unit | on (default value "1") | Already default; remove. |
| `BENDER_NATIVE_FORMAT_FUSION` | callgraph-executors | removed (always on) | Done (Phase 3e): the fusion is the default and the switch no longer exists. Its runtime guard had been silently declining every site since the AOT image began setting the FFI-JIT sandbox bit; it now masks that bit like the fill primitive and pushes string/format's C frame so errors unwind exactly. |
| `BENDER_NATIVE_KNOWN_CALL` | loop-executor-call | off | Candidate default after a continuation differential; the runtime still proves every call. |
| `BENDER_NATIVE_PC0_ENTRY` | loop-executor | off | Candidate default: only narrows where the entry guard is emitted. Needs golden refresh plus entry-cost suite. |
| `BENDER_NATIVE_CONT_STATIC` | callgraph-executors | off (linalg-native-gen sets it) | Candidate default: selection-only, guarded at run time. Measure code size first. |
| `BENDER_EXECUTOR_LEAF_MIN_CALLS` | callgraph-executors | infinite, so leaf executors are off | Pick a measured default threshold (profile-gated tier). |
| `BENDER_EXECUTOR_EDGE_MIN_CALLS` | callgraph-executors | built-in threshold | Internal tuning knob; keep undocumented. |
| `BENDER_NATIVE_SCALAR_LOOP`, `..._SCALAR_RANGE`, `..._SCALAR_WRITE_TAGS`, `..._SCALAR_LOOP_TAIL` | loop-executor, native-scalar-loop | off | Experimental scalar residency; each has its own suite. Promote one at a time after review. |
| `BENDER_NATIVE_NUMERIC_LOOP` | native-numeric-loop | off | User-directed bounded experiment; keep opt-in or delete. |
| `BENDER_NATIVE_TVEC` | loop-executor-tvec | off (linalg-native-gen sets it) | Candidate default: boxed tvec access inline. The precompiled linalg kernels already rely on it. |
| `BENDER_NATIVE_TVEC_REGION`, `..._TVEC_REGION_BOUNDS`, `..._TVEC_HOIST`, `..._TVEC_REGION_INLINE_NORMALIZE`, `..._TVEC_STRIPS`, `..._TVEC_REGION_DIV` | loop-executor, native-tvec-* | off | Experimental; the tvec suite is a known failure on master. Keep opt-in until it passes. |
| `BENDER_NATIVE_DIVIDE` | native-tvec-loop (C runtime reads it too) | off | Only together with `TVEC_REGION_DIV`; follow that tier. |
| `BENDER_NATIVE_STRICT_DIV` | (removed) | removed (always strict) | Done (Phase 3g). The switch had become dead: its only reader, `tools/native-divide.ben`, had no importer since the divide quarantine, and the live Tier-B division (`tools/native-exact-divide.ben`) already puts both operands behind an opaque barrier unconditionally (test-native-divide showed default, strict and all-flags output byte-identical). The module and the switch are deleted, so emitted Tier-B bytes do not change. The fold it guarded against was still live in Tier-A typed kernels, which it never covered: `(/ x -1)`, `(* x -1)` and `(- x)` (bytecode `mulim -1`) on a `:double` emitted `x / -1` / `x * -1`, and clang folded them into a negation, so `(- q)` for q = 0x7ff8000000000011 gave 0xfff8000000000011 under --native and 0x7ff8000000000011 in the VM. Tier-A immediates the compiler could fold (`*`/`/` by 1 or -1, `+`/`-` 0) now go through the opaque `NXTA_K`; other immediates stay literal (x / 2 -> x * 0.5 is exact). Gate: test-native-nan-order. Measured cost: none above noise on the perf.ben rows, nbody and spectral-norm. |
| `BENDER_NATIVE_MAIN_REGION`, `..._MAIN_REGION_V2`, `..._MAIN_DIV`, `..._MAIN_CFUN` | native-main-* (runtime reads some) | off | Experimental main-region tier; keep opt-in. |
| `BENDER_NATIVE_PRIVATE_CALLS` | callgraph-executors, callgraph-native-lib | off | Private ABI producer; the private-registration suite is a known failure on master. Keep opt-in. |
| `BENDER_NATIVE_CAPTURED_STATE_LEAF` | callgraph-executors | off | Captured-state suite is a known failure on master. Keep opt-in. |
| `BENDER_NATIVE_ARRAY_SCAN_C_BATCH` | native-array-regions | off | Credit-window variant of the array scan; measure, then pick one behaviour. |
| `BENDER_NATIVE_MANDEL_REGION`, `..._REGION_PROOF`, `..._REGION_ARG_BOUND`, `..._REGION_PUBLISH`, `..._POLL_VISIBLE` | native-pc0-entry, native-region-emit | off | Research modes of the proof-carrying region work; keep as internal test hooks. |
| `BENDER_EXEC_DEBUG`, `BENDER_CALL_DEBUG`, `BENDER_INLINE_DEBUG`, `BENDER_SHAPE_REPORT`, `BENDER_SEED_DEBUG`, `BENDER_NATIVE_RECURSIVE_REPORT` | various | off | Debug output; fold into one debug variable. |
