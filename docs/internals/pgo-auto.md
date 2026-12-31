# Automatic PGO (todos.md A1, A2) and the JIT design note (A3)

AI-authored. Implementation: `src/boot/boot.ben` (`aot-sources-tag`,
`aot-source-identity`, `aot-pgo-stamp`, `aot-auto-groups`, `aot-auto-evict`,
`aot-cache-gc`, the "automatic training" block in `aot-compile`),
`tools/mkimage.ben` (evidence slots in the binary launcher) and
`src/core/vm.c` (`bender_profile_auto_source_hash`, the `.workload` record).
Tests: `test/suite-pgo-auto.ben`.

## What happens with no flags

1. `bender --aot app.ben --native` hashes every source, include and extra C
   file (FNV-1a 64 over the bytes, memoized) and compiles the tag of that hash
   into the binary as `-DBENDER_AOT_SRC_HASH`.
2. Ordinary runs of the binary record evidence. The first run writes the base
   profile `<key>.jdn`; later runs write one of three fixed slots
   `<key>.jdn.run-<tag>-<n>.jdn`. When the slots are full the launcher only
   probes four paths and does not profile, so the cost is bounded: at most
   four profiled runs per distinct source content. Each profile gets a
   `<profile>.workload` record: argv, stdin bytes (regular file up to 1 MiB),
   a `:replayable` verdict with a reason, the source tag, and an FNV hash and
   byte count of the observed stdout. A run is not replayable when stdin is a
   pipe or terminal, is larger than 1 MiB, argv has whitespace or quotes, or the
   platform cannot capture stdin (Windows). Such runs are kept as evidence
   that exists but are dropped by the next build with the reason printed
   (`auto-PGO dropping ...: not replayable: stdin-not-replayable`).
   A run is recorded when it made at least `BENDER_AUTO_PGO_MIN_CALLS` (10000) calls OR ran at least `BENDER_AUTO_PGO_MIN_MS` (50) ms, so native-loop programs with few calls are covered while trivial runs write nothing.
3. A later `--native` build (without `--no-auto-pgo`, `-c/-S/-E`, `--release`,
   `--upx`) looks for a published cache. If none applies it groups the
   matching evidence by workload (argv + stdin). With 2 or more recorded runs
   it runs the `--pgo-auto` pipeline in soft mode: merge per workload,
   regenerate the oracle by running the interpreter on the current sources with
   the replayed argv/stdin, build the seeded binary, run it on every workload
   and compare stdout byte for byte with the oracle, then publish a v3 cache
   and install. Any failure prints the reason and falls back to the
   unoptimized build; evidence whose run does not reproduce (non-deterministic
   output) is quarantined, never trusted. The oracle stays interpreter-based;
   the recorded stdout hash is provenance only.
4. Builds after that take the existing v3 path ("verifying N cached
   workloads"), which replays the stored oracles through the same gate.

## Cache identity (A2)

* Sources are identified by `[realpath "fnv64:<hash of bytes>"]`. mtime is not
  consulted for freshness (`aot-cache-fresh?` was removed). `touch` keeps the
  cache; a one-byte edit invalidates it. Evidence recorded against other
  content is deleted, so it cannot occupy slots. Path moves do not matter for
  the tag.
* The v3 manifest records `:schema` (profile and workload-record format,
  `aot-pgo-schema`) and `:stamp {:schema :compiler :target}`. The compiler
  stamp is `bender/version` plus the executable size; the target is
  `os/arch` + `os/which`.
  * Same schema, different compiler or target stamp: the stored oracles
    belong to another compiler, so the manifest is not applied directly. Its
    raw per-workload profiles re-enter as groups and the build regenerates
    oracles, re-runs the gate and republishes under the new stamp. The
    observations are reused, only the verification is redone.
  * Different schema: the manifest (and its records) is discarded.
    Bump `aot-pgo-schema` whenever the profile or workload record format
    changes.
* Imported modules that are not named as `--include` files are not hashed
  (the AOT driver does not track them). Pass them with `--include` if they
  affect output.

## Bounds

* Per key: 3 slots plus the base. Orphaned `.pending` reservations older than
  an hour are removed.
* `<key>.rev-*` generations not referenced by the current manifest are removed
  after each publication.
* The cache directory is capped at 64 MiB: the oldest files of other keys are
  evicted first (mtime orders eviction only).

## Not done

* Explicit `--pgo`, `--release` and `--upx` still need a published v3 cache;
  `--release` does not auto-train.
* Forced collection (`BENDER_AUTO_PGO=1`) keeps unique per-pid sidecars and
  is unbounded by design (diagnostic).
* The interpreter oracle runs once per workload at the training build. For
  long-running programs that is the dominant cost of that single build.

## Sharing development observations

The AI-authored `bender build --shared-pgo` path shares a **development
image's** VM observation with the direct JIT and production WPO. It is
separate from legacy `--pgo-auto` aggregation and the JIT's explicit
image-UUID shape experiment. Plain builds retain their existing policies.

* **Collect:** `--dev --shared-pgo` creates a fresh epoch in the normal PGO
  cache. A collecting launch delays JIT startup, so original-PC branch and
  receiver counts describe VM execution. One process per source can train
  at a time. The runtime uses its normal qualification floors (10,000 calls
  **or** 50 ms by default). `BENDER_NO_PROFILE=1` skips collection.
* **Run again:** the dev image can use its completed observation, or the
  compatible previous epoch identified at build time. A hot numeric leaf
  still has to pass the JIT's bytecode, calling convention, argument range
  and floating-point checks. With `BENDER_JIT_REPORT=1`, `shared-jit`
  reports how many seeded entries actually executed. A `--no-jit` dev image
  can collect the same evidence for AOT. Explicit JIT shape training or an
  explicit JIT profile takes precedence on a JIT-enabled launch.
  The JIT reader accepts at most 32 named arithmetic leaves (8–32
  operations, 1–8 numeric arguments, at least 256 calls). It skips raw
  profiles larger than 8 MiB. Other definitions still use normal warmup;
  the WPO consumer has its own eligibility rules.
* **Compile:** `--production --shared-pgo` looks up the newest compatible,
  replayable dev observation for the canonical source path. The output name
  and JIT policy may differ. The source and literal dependency contents,
  toolchain, runtime and bytecode configuration are checked; the WPO v2
  validator then matches project rows to definitions and exact bytecode.
  The build logs `WPO feedback accepted` when it selects an observation;
  individual optimizations still have their own admission tests. Missing or
  unusable observations leave static optimization available.
* **Retrain:** rebuild the dev image and run the new workload. Each image
  normally fills at most one epoch. Counts from earlier epochs are not added
  together, and observations are not type proofs.

Reproduce the shared-profile regression with Clang, Python 3, and
`make NATIVE_EXECUTORS=1 CC=clang test-shared-dev-feedback`. On macOS and
Linux it checks JIT and C AOT on ARM64 or x86-64, plus the direct object on
ARM64.

## A3: broader legacy-profile integration (design)

The legacy profile is a table of per-function rows (calls, parameter and
return types, loop counts). It is produced by the VM collector and consumed
at build time by `tools/callgraph.ben`. The JIT (`bender_auto_jit_*`) has no
access to it. A design that reuses the same records:

1. Read side: at binary start the launcher already knows `<key>` and the
   cache directory. If a v3 manifest matches `BENDER_AOT_SRC_HASH`
   (checked with the same tag, schema and stamp) the launcher mmaps its
   aggregate profile once and hands the JIT a read-only table keyed by
   function identity (`file:line:name` or the bytecode hash the JIT already
   computes). The JIT uses it to (a) skip the warm-up counter and compile hot
   functions at first call, (b) pick specialization types for params and
   returns (feeds B3), and (c) lay out cold paths out of line. A mismatching
   tag means the program changed, so the JIT ignores the file and uses its
   own counters; correctness never depends on the profile because guards plus
   deopt remain the safety net.
2. Write side: the JIT already counts calls and sees types at runtime. At
   exit it can merge those counters into the same slot file the interpreter
   collector writes (same schema, same `.workload`), so JIT-run programs
   contribute evidence for the next AOT build. Because the evidence slots are
   fixed and bounded, this needs no new retention policy.
3. Versioning: observations are valid across compiler versions (that is the
   point of the stamp), so the JIT must treat the profile as hints only and
   re-derive anything compiler-specific (native entry addresses, tier
   decisions) itself. A schema bump discards the file for AOT and JIT alike.
4. Concurrency: the JIT must read only published (`.jdn`, not `.pending`)
   files; publication is by link/rename, so a reader never sees a partial
   profile, which matches the existing launcher contract.
5. Open questions for the owner: whether JIT-side merge happens at exit or in
   a background lane (overhead budget), and whether the workload record
   should also carry a coarse "phase" histogram so the JIT can distinguish
   startup-only from steady-state code.

## Replay safety (review follow-ups)

* A recorded run is replayable only if it had no effects beyond argv, stdin,
  source reads and stdout/stderr. `bender_sandbox_assert` is the single
  chokepoint: subprocess, network, FFI, file write/create/remove/rename,
  threads, signals, chroot and dynamic modules mark the run
  (`:reason side-effect-<kind>`); `os/setenv` notes itself. Such runs keep
  their slot (so the binary stops profiling) but never count toward training
  and are never replayed.
* Every replay (oracle and candidate) gets stdin from the recorded bytes or an
  empty device, and a wall-clock limit enforced with `os/spawn` +
  `ev/with-deadline` + `os/proc-kill`: candidate max(10x recorded wall, 5 s);
  the interpreter oracle, being far slower than native code, max(100x, 30 s).
  `BENDER_AUTO_PGO_REPLAY_MIN_SEC` overrides both floors (testing).
* Publication order is workload record first, profile second; orphans,
  crashed reservations (5 min), `.pending.workload` leftovers and excess
  quarantines are cleaned for the current key. Cache locks older than 10
  minutes are removed; a held lock is reported when auto-training is skipped.
* Cache cleanup uses `os/lstat` and never follows links.
* A cached oracle that stops matching (for example an imported, unhashed
  module changed) retires the manifest once; the next build re-derives oracles
  from the evidence and quarantines it if it still cannot reproduce.
* Three non-qualifying runs of the same sources stop profiling
  (`<key>.jdn.small-<tag>-<n>` markers).
* A binary built with `--no-auto-pgo` is compiled with
  `-DBENDER_AOT_TRAINED=1` (as is a gated binary), so its unforced runs never
  start the profiler and cost the same as `BENDER_NO_PROFILE=1`. Profiling
  costs roughly +69% instructions on binarytrees (+89% merkletrees, +82% lru):
  every call looks up a profile entry and records argument types, and every
  branch and receiver read updates edge/type tables. `BENDER_AUTO_PGO=1`
  still forces collection.
* Evidence carries a hash of the main source path; apps sharing an output
  basename keep each other's evidence. The v3 manifest is still one per
  basename, so such apps retrain from evidence after the other one is built.

## Successive WPO feedback

The AI-authored WPO feedback path is enabled for linked `--native` builds
with `BENDER_WPO_PGO=1 BENDER_WPO_SCALAR=1`. Each build reserves a fresh
slot name for the existing auto-PGO runtime collector, including binaries
installed through the ordinary PGO parity gate. A replay never fills a slot.
At the next build the compiler uses the newest compatible build's completed
observation. Counts do not accumulate over earlier builds, so a different
workload on a newly built binary can redirect specialization. The existing
auto-PGO runtime call/time floors and replayability rules apply.

WPO slots live beside the normal auto-PGO cache under `wpo-<output identity>-*`.
Their companion workload records bind counts to the build's source and
compiler configuration. The compatibility stamp includes source bytes,
`--include` and recursively resolved literal import dependencies, externs,
the Bender executable, runtime archive and headers, AOT tools, architecture,
C compiler and code-generation options. It ignores mtimes. When the
dependency closure cannot be determined (for example, a dynamic loader
expression, user-defined macro, foreign C input or arbitrary linker flag),
WPO feedback is unavailable and the build can proceed with static ranking.

The AI-authored v2 handoff (`--wpo-profile PATH`) contains a single JDN
value. Its provenance records the build stamp, workload digest (arguments,
stdin presence and bytes, stdout hash), and path. A workload checksum covers
the original dump bytes. These checks detect stale or mixed files; they
provide no authentication. Each accepted row must match a unique project
definition by source, line, name, code generation and every bytecode word.
The runtime snapshots at most 1,024 words per definition. Longer bodies
receive static planning. The old v1 count-only handoff remains readable by
the tool, but old build epochs cannot supply v2 observations.

Rows contain calls, joint argument signatures, per-PC receiver tags,
call edges and `[fallthrough, taken]` branch counters. WPO training records
these events without the legacy 1-in-16 sampling. A mixed run observes only
branches that reached the interpreter. For branch layout, run the training
binary with `BENDER_WPO_TRAIN_VM=1` to bypass frame executors while its WPO
collector is active, then rebuild with the same output path and options.
This does not disable independent native kernels. Boxed frame executors
hint a direction only for unsaturated branches with at least 64 observations
and a 90% majority. Both successors and the original poll stay present.
At a call PC, a unique observed name must agree with the static call graph
and both descriptors must qualify. The default WPO threshold is 64 calls;
`BENDER_EXECUTOR_EDGE_MIN_CALLS` overrides it. The live guard remains required.
The AI-authored inliner also ranks observed non-tail sites by call count.
It charges eight units for the guard plus the callee's words, constants and
frame slots. Its separate budget is `min(BENDER_WPO_BUDGET, 256)`. A hot
site still needs a unique, statically resolved target, a supported body
and the live descriptor, stack and poll checks. The existing planner
handles nested inline trees and per-value variants.

With `BENDER_WPO_AOT_MACHINE=1`, the AI-authored linked loop planner can
also use matched VM transfers to price conversions and guide branch layout.
The graph, source PCs, actual bytecode, live descriptor, constants and
admission guards remain independent of those costs.

`BENDER_WPO_AOT_REGIONS=1 BENDER_WPO_AOT_RANK_REGIONS=1` ranks verified
boxed arithmetic spans by estimated dispatches per growth unit. The
per-function budget is 256 units. It charges for the hook, guards,
instructions and slot conversions. Transfer counts apply at their
source and destination. A later visit can establish a lower bound along
a unique preceding fallthrough chain. Missing traffic remains unknown.
The ranker rejects mixed, sampled, saturated and incompatible evidence.
Without usable counts the unranked selection stays intact. Build and
rebuild with the same switches; set `BENDER_WPO_TRAIN_VM=1` when running
the training executable. `BENDER_WPO_NOTES=1` reports estimates, decisions
and fallback reasons. Use `span_hits` to distinguish actual execution
from estimated traffic: a loop strip can bypass a boxed hook entirely.
Run `make NATIVE_EXECUTORS=1 test-wpo-aot-machine` on a supported Clang
host with Python 3 to reproduce the linked ranking and fallback checks.

The optional `:lengths` rows are `[pc attempts shortest longest]` for
indexed reads. Counts include invalid keys. VM training can nominate up to
four reads per definition, ordered by frequency. By default each needs
at least 64 unsaturated observations of one receiver type with one
positive length.

`BENDER_NATIVE_TWO_LENGTH_READ=1` also admits two positive sizes for
the same receiver tag, each observed at least 64 times. Set the option
for both the training build and the rebuild. The optional v2 field
`:length-distribution` contains ordered `[pc shortest-count longest-count]`
rows. A singleton has zero in the last column. Counts must sum to the
corresponding range's attempt count. A third length, empty receiver,
non-indexed operand or saturated counter makes the row `[pc :open]`.
An exclusively non-indexed read can have an open row without a range.
Earlier profiles with just a minimum and maximum cannot nominate two
sizes. The more frequent size goes first; each live length comparison
has its own index bound. An intermediate length still misses.
`BENDER_NATIVE_TRAINED_READ=0` disables these guards. The live tag, length
and key must match before loading. A miss continues through the usual
read cases. `BENDER_NATIVE_BYTE_READ` controls the independent string,
symbol and keyword `get` and byte sequence `in` paths, defaulting to
`BENDER_WPO_DIRECT`. Invalid `get` indices return nil; an invalid `in`
resumes the VM at the original instruction to raise the error.
Feedback never seeds inference. The ordinary PGO parity gate remains independent.

`bender build --production` and `bender build --wpo` use the WPO cache
without invoking automatic parity replay. `--no-pgo` disables that cache.
For low-level `--aot`, `--no-auto-pgo` disables collection and reuse.
`BENDER_NO_PROFILE=1` disables runtime collection; use it for timed runs.

On a native-executor host with a C compiler and POSIX `cksum`, run
`make test-wpo-feedback` to verify the collector and handoff using successive
real linked builds in an isolated cache, including a parity-gated build,
workload reversal, forced fallback, stale inputs and malformed observations.
`make test-wpo-profile-v2` verifies a change in branch direction after
retraining, call selection, held-out output, checksum refusal and `--no-pgo`.
With Python 3 and a native-executor build, run
`make NATIVE_EXECUTORS=1 test-wpo-inline-feedback` and
`make NATIVE_EXECUTORS=1 test-wpo-read-feedback` separately. These count
completed inlines and guarded read hits at original PCs on held-out inputs.
