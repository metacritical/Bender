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
- **`BENDER_NATIVE_EXECUTORS` and the `NATIVE_EXECUTORS=1` build flag.** Decide whether executors
  should simply always be built in.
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
| `BENDER_NATIVE_EXECUTORS` | tools | | | |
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
| `BENDER_NATIVE_STRICT_DIV` | tools | | | |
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
