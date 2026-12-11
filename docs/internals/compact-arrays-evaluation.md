# Compact small arrays and Goose-mission memory ideas: phase 1 evaluation

AI-authored evaluation (agent-run builds, measurements and review), done at
the user's direction on 2026-12-11. Phase 1 only: deterministic, timing-free
measurements (peak RSS, allocator requests, GC collection counts). No
wall-clock timing was taken, because another agent was timing on the same
machine. Host: macOS arm64, Apple clang, default `make` build.

Base: master `d888d1d84`. Each candidate was rebuilt on that base so all
rows compare against current master:

| Variant | Source | How enabled |
|---|---|---|
| base | master | default |
| i8 | master, `-DBENDER_EXPERIMENTAL_ARRAY_INLINE8` | `BENDER_ARRAY_INLINE8=1` |
| isa | `perf/inline-small-arrays` (4d1bd9fb8) cherry-picked: branch `perf/compact-eval-isa` | default-on by design |
| isa-gate | isa plus the uncommitted `vm_gc_gate_impl.h` retune from `/private/tmp/bender-isa` (minor scale 96 to 160, base 8 to 1 MiB): branch `perf/compact-eval-isa-gate` | default |
| geo | `agent/compact-geometry-320` (2 commits) cherry-picked: branch `perf/compact-eval-geo` | `make ARRAY_INLINE=1` |
| geo-grace | geo | plus `BENDER_GC_REQUEST_GRACE=1` |
| cells | master, `-DBENDER_ARRAY_CELLS=1` (existing D2 backing pool) | `BENDER_ARRAY_CELLS=1` |
| pace-control | master with the plain-fiber minor trigger at 2/3 (scale 64, base 16/3 MiB), no layout change: branch `perf/compact-eval-pace-control` | default |
| base-noscratch | master | `BENDER_SCRATCH_BUFFERS=0` (G0a off) |
| slab48 | master plus only isa's 48 B slab class (nursery-pages arrays sized for 9 classes): branch `perf/compact-eval-slab48` | default |

Both cherry-picks were clean except one expected conflict: isa deletes
`test/c/test-array-inline8.c`, which master had since edited.

## Tools

`bench/micro/extended/memory-census/`:

- `malloc_count.c` is an interposer (DYLD_INSERT_LIBRARIES on macOS,
  LD_PRELOAD on glibc). It counts malloc/calloc/realloc/free requests.
- `census.py` runs each workload in VM and native-AOT mode (the suite's
  manifest build line). It reports peak RSS of the stock program (wait4
  ru_maxrss), allocator counts and a `gcstats` snapshot from a copy that
  prints `gcstats` at exit, and checks stdout against the suite oracle.
- `node-bytes.ben K` keeps 2^20 `(array/new-filled K nil)` live and reports
  the RSS and slab growth per array. The holder's 8 bytes per element are
  included.

Workloads: binarytrees 16, merkletrees 16, lru 1000 10000000, json-serde
sample 10000. All 70 census cells and every repeat matched the oracle.

## Results

Peak RSS in MiB. The first column is the census run; the bracket is two
repeat runs. Identical-counter runs (base vs i8) differ by up to about
2.5 MiB, so treat smaller differences as noise.
"mallocs" is malloc+calloc requests for the whole process.

| Workload / mode | base | isa | geo | cells | pace-control |
|---|---|---|---|---|---|
| binarytrees VM | 112.6 [116.3, 112.7] | 94.9 [96.1, 95.0] | 123.5 [125.9, 126.0] | 112.8 [113.1, 116.6] | 88.6 [90.5, 90.5] |
| binarytrees AOT | 111.6 [114.9, 114.8] | 96.3 [96.2, 96.5] | 113.6 [115.6, 115.7] | 111.8 [113.8, 111.8] | 93.2 [96.5, 96.4] |
| merkletrees VM | 143.4 [143.4, 147.0] | 114.6 [117.4, 117.7] | 113.8 [117.5, 117.6] | 144.1 [146.5, 147.8] | 119.5 [123.0, 119.5] |
| merkletrees AOT | 145.4 [148.9, 148.9] | 113.8 [116.0, 115.9] | 122.8 [125.1, 125.0] | 146.1 [149.5, 149.6] | 110.7 [110.6, 110.6] |
| lru VM | 31.1 [31.2, 32.5] | 25.8 [29.1, 28.0] | 28.9 [29.0, 29.0] | 29.5 [30.5, 30.8] | 31.0 [31.7, 31.4] |
| lru AOT | 29.7 [30.6, 29.9] | 25.4 [26.7, 26.5] | 23.9 [25.5, 26.4] | 30.7 [31.5, 29.3] | 29.2 [28.8, 28.7] |
| json-serde VM | 80.8 | 80.4 | 81.9 | 82.8 | n/a |
| json-serde AOT | 82.6 | 82.7 | 80.9 | 84.2 | n/a |

Allocator requests and collections (VM; AOT is within 1%):

| Workload | variant | mallocs | frees | majors | minors | fiber minors |
|---|---|---:|---:|---:|---:|---:|
| binarytrees | base / i8 / cells | 14,995,054 / 14,995,054 / 21,917 | 12,890,255 / same / 14,260 | 3 | 2 | 10 |
| binarytrees | isa | 9,142 | 1,496 | 3 | 3 | 15 |
| binarytrees | geo (grace on or off) | 9,142 | 1,504 | 4 | 5 | 20 |
| binarytrees | pace-control | 14,995,054 | 13,283,473 | 3 | 2 | 15 |
| merkletrees | base | 14,995,265 | 12,890,457 | 2 | 2 | 10 |
| merkletrees | isa / geo | 9,346 | 1,703 | 4 | 5 | 20 |
| merkletrees | cells | 34,914 | 27,236 | 2 | 2 | 10 |
| lru | base | 9,025,855 | 8,883,203 | 51 | 9 | 29 |
| lru | isa / geo | 18,394 | 10,939 | 69 | 32 | 58 |
| lru | isa-gate | 18,394 | 11,094 | 69 | 68 | 177 |
| lru | cells | 35,595 | 27,957 | 51 | 9 | 29 |
| json-serde | all array variants | about 260,700 | about 843,000 | 2 | 0 | 3-4 |
| json-serde | base-noscratch | 820,760 | 1,400,612 | 2 | 0 | 5 |

isa-gate peak RSS: binarytrees 113.0/113.2, merkletrees 130.6/130.5,
lru 24.0/20.2, json-serde 88.5/87.3 (VM/AOT). Full tables:
`census.md` in the census output directories listed under Evidence.

Live bytes per small array (`node-bytes.ben`, RSS growth per live array,
minus the holder's 8 B):

| Slots | base | isa | geo | cells |
|---:|---:|---:|---:|---:|
| 2 | 52.8 | 56.7 | 71.1 | 53.1 |
| 4 | 68.9 | 71.0 | 71.0 | 69.2 |
| 8 | 101.0 | 104.9 | 104.8 | 101.8 |

Repeats of this probe move by about 4 B (pace-control, with the same layout
as base, measured 56.5 for 2 slots).

## What the numbers say

1. **No candidate makes a live small array smaller on macOS.** Apple's
   malloc keeps 16-64 B blocks without a per-block header. So base's 32 B
   header plus a 16 B buffer already costs about what isa's single 48 B slot
   costs, and geo's 64 B slot for two values is about 35% larger. On glibc,
   malloc(16) takes a 32 B chunk, so isa could save about 16 B per 2-slot
   array there. That was not measured: this host has no Linux.
2. **Most of the RSS reduction comes from collecting more often.** Inline
   elements count as slab bytes, which pace the nursery and promotion
   triggers. Malloc'd buffers don't. isa runs 1.5x (binarytrees) to 2x
   (merkletrees, lru) as many scoped minors, and lru 35% more majors.
   pace-control has the same layout as base and only fires minors at 2/3 of
   the trigger. It matches isa's fiber-minor count on binarytrees (15) and
   gets equal or lower RSS on both tree programs. It does not reproduce
   isa's lru reduction (about 10-15%), which comes with 18 more majors.
3. **The certain gain is allocator traffic.** isa and geo remove about
   15 million malloc/free pairs from each tree program and 9 million from lru.
   cells removes them too, without changing collection counts or RSS. That
   can only show up as time, so it waits for phase 2.
4. **i8 does nothing on these workloads.** It only applies to a VM
   `MAKE_ARRAY` with exactly 8 values. Counters and RSS equal base. A
   synthetic 8-element loop confirms it works (100,000 mallocs avoided).
5. **The isa-gate retune trades memory for fewer collections.** It gives up
   isa's tree-memory gain (merkletrees 114 to 131 MiB) and triples lru's
   minors.
6. **Grace changes nothing measured.** geo and geo-grace have identical
   counters on all four workloads. RSS differences are within noise.
7. **G0a scratch buffers (already default-on) pay off.** Turning them off
   raises json-serde from 81 to 117 MiB and mallocs from 0.26 M to 0.82 M.

## Correctness

| Check | isa | geo |
|---|---|---|
| Outputs, 4 workloads x VM/AOT | exact | exact |
| `suite-gc-stats` (no major during churn) | 43/43 | 42/43 without grace, 43/43 with grace |
| GC verify (`BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1`), binarytrees and merkletrees 12, VM and AOT, arena on and off | pass, outputs exact | pass, outputs exact |
| Own suites | suite-array-inline 243/243, suite-array 69/69 | suite-array-compact 14/14 |
| `make test-array-ensure test-gc-pressure` | pass | not run |
| Own C gates | (in test-array-ensure) | `test-array-compact`, `test-gc-request-grace`: pass |
| `make test-gc-nursery-pages` (`BENDER_NURSERY_PAGES=1` builds) | **abort** (base passes) | not run |
| `make test` (default build, clang, `-j4`) | **pass**: exit 0, 204 suites, 61,784/61,784 assertions, 0 skips | R322 (earlier run): pass with grace on |

**isa defect after rebase.** isa adds a 9th slab class (48 B). Master's
nursery-pages experiment hardcodes 8 classes: `gc_nursery_pages.h`
(`current[8]`, `alternate[8]`, `empty[8]`), loops in `gc_nursery_pages.c`
and `gc_nursery_lifecycle.h`. `test-gc-nursery-pages` aborts on isa and
passes on base. The fix is to size those arrays and loops by the class
count. `perf/compact-eval-slab48` does this, and the test passes there.
Default builds compile nursery pages out, but the gate must pass before isa
can merge. isa also leaves stale `test-array-inline8` and
`test-array-inline8-promotion` Make targets (and `test-inline8-promotion.c`)
that reference the experiment isa removes.

## Risk review

- **Data pointer.** All three keep `array->data` as a valid pointer to
  `count` elements, so the VM, native emitters (`loop-executor.ben` already
  checks `capacity` before reusing an array), GC marking and marshal read it
  unchanged. Inline objects never move. Unmarshal decodes classic arrays (i8)
  or rebuilds through the constructors (isa).
- **Ownership.** The inline bit is array gc.flags bit 0x10000. No other array
  flag uses it: buffers and tuples use the same bit value for their own
  types. The runtime never frees, reallocs or replaces `data` except in
  `array.c` and the sweep, and both are guarded. C extensions that free,
  realloc or replace `array->data` break. The header already forbids that
  (`bender.h`), but it is an ABI-visible contract change for isa, because
  isa's inline storage is on by default.
- **Growth.** Spill copies to malloc'd storage and charges the whole buffer
  as pressure. The inline tail stays reserved until the object dies (dead
  space for arrays that grow).
- **Capacity.** isa rounds capacity up to the slot (for example `(array/new 1)`
  gets capacity 2). This exposed one real assumption (`debug/arg-stack`),
  which isa fixed. geo keeps the requested capacity.
- **Slab classes (isa only).** The 48 B class also changes tables (48 B) and
  2-tuples: they move from 64 B to 48 B slots. `BenderFiber.nursery_cur`
  grows to 9 entries. That is a public struct layout change, so AOT images
  must be rebuilt (they already are, from `build/bender.h`).
- **Portability.** isa is plain C99 sized from `sizeof`/`offsetof`, with no
  64-bit assumption beyond what slab alignment needs. geo is limited to
  GCC/Clang, POSIX, NaN-boxed 64-bit arm64/x86-64, so it would be off on
  MSVC/Windows.
- **GC pacing.** Moving bytes into slab slots changes when collections run
  (item 2 above). This is the source of geo's churn-test failure and the
  reason for both the grace and the isa-gate retunes.

## Other Goose-mission ideas

| Idea | State on master | Coverage today | Measured here | Default-on viability |
|---|---|---|---|---|
| Per-VM virtual reservation for slab pages (G1 arena) | Implemented; default-on on macOS only (`gc_slab.c:81`), off on Linux/Windows "until their trim paths are tested" | g1a/g1b results, arena on/off in GC-verify runs | GC verify passes on and off | Already default on macOS. Enabling it on Linux/Windows is the open item; it needs those platforms to test |
| RSS trim at majors (G1b) | Default `major` mode | g1b-trim results | not re-measured | already default |
| Scratch buffers in C string builders (G0a) | default-on | `make test`, g0a results | json-serde 117 to 81 MiB, 3x fewer mallocs | already default; keep |
| Pooled array backing cells (D2, `BENDER_ARRAY_CELLS`) | compile-time plus env opt-in, POSIX reservation | test-array-cells(+fork, poison) | about 15 M fewer mallocs with collections and RSS unchanged | candidate for phase-2 timing. Needs a non-POSIX path (it falls back to malloc) and a default-on decision |
| Inline small arrays | 3 candidates above | see Correctness | see Results | isa only, after the fixes below |
| Two-slot coallocation scratch (inline2) | rejected (`binary-trees-coallocation-final-verdict.md`) | none | not measured | superseded by isa |
| GC-managed C-layout structs (tree-gc item 2) | design only | none | n/a | needs language design; the real per-node win (16-24 B nodes) |
| Escape analysis for constructors (G3a) / flat captures (G3c) | G3-pre is a report-only inventory (`compiler-c0-g3-pre-audit.md`); no lowering | none | n/a | not implementable as a quick win; the 30%-provable stop gate is unresolved |
| Nursery page ownership (C3a, `BENDER_NURSERY_PAGES`) | compile-time experiment, default 0 | test-gc-nursery-* | not measured | experimental; must be fixed for isa's 9 classes first |
| Region/arena for strict procs (G4) | skipped by user decision | none | n/a | n/a |
| Compact closure captures | only as dirty-worktree snapshots (`experiment/compact-capture-*` have no commits beyond a 1,116-commit-old base); "no-go pending evidence" in `recent-worktree-optimization-audit.md` | none of the four workloads is closure-heavy | not measurable from current sources | needs re-implementation on master plus a closure-heavy benchmark |
| Compact record arena (C fixture, `compact-record-footprint`) | test-only C feasibility fixtures on master; no production allocator | `make` compact-record footprint targets | not measured | a precursor to GC-managed structs, not a runtime feature yet |

## New ideas suggested by these measurements

1. **Charge malloc'd array/table backing to the nursery trigger** (or retune
   the plain-fiber trigger). pace-control shows the tree-memory win needs no
   layout change. It must be timed against the extra minors.
2. **Minimum first-growth capacity for empty arrays and buffers.** json-serde
   makes 1.67 million reallocs (167 per document). `@[]` followed by 5
   pushes costs 1 malloc and 2 reallocs; a first growth to 4 slots would
   remove one. This is cheap to test by realloc counts.
3. **A 48 B slab class on its own (measured: no effect).** Branch
   `perf/compact-eval-slab48` adds only the class. It also sizes the
   nursery-pages arrays for 9 classes, which makes `test-gc-nursery-pages`
   pass. RSS, allocator and collection counts on the four workloads equal
   base within noise. json-serde's end-of-run heap drops from 54.4 to
   53.0 MiB. Not worth merging alone.

## Recommendation

- **i8: keep it as a default-off layout option** (user decision, made after
  this evaluation). It never fires on these workloads; it now coexists with
  isa on `perf/compact-isa`.
- **geo: do not pursue.** It makes 2-slot arrays 35% larger, binarytrees
  RSS higher, and it needs the grace policy to pass the churn test. grace
  showed no measurable effect. It is also GCC/Clang/POSIX only.
- **isa: the only layout candidate worth phase 2.** It is default-on,
  portable and has the lowest malloc counts. Before merge: fix the 8-class
  hardcoding in the nursery-pages code; remove the stale inline8 Make
  targets and test; keep `make test` passing (it passes now), pass the `NATIVE_EXECUTORS=1` native suites and
  an independent strong-tier GC review. Then phase 2 must time it against
  base, cells and pace-control on all four workloads. Accept it only if it
  is faster or neutral everywhere. On macOS its memory benefit is pacing,
  not layout, so a speed win from fewer mallocs is its actual case.
  Estimated effort: about half a day for the fixes and gates, plus the
  timing run.
- **Pacing:** time pace-control (or backing-byte charging) in phase 2. It
  gives the tree-memory reduction with no layout or ABI change.

## Phase 2 (timing) plan

Use a quiet machine. Time each workload in VM and native AOT, alternating
the order of the arms (ABAB) with enough repeats for a confidence interval.
Arms: base, isa (with the nursery-pages fix), cells, pace-control and
isa plus the pace change. Gate: every row of the micro, extended and
Benchmarks Game suites within 3% of base or faster, as `tree-gc-memory-phase.md`
item 6 requires. Record the GC pause histogram (`gc-pause-report.py`)
alongside, because isa and pace-control run more collections.

## Evidence

- Census outputs: `/private/tmp/ce-census/` (`census.jsonl`, `census.md`),
  `/private/tmp/ce-census-pace/`, RSS repeats `/private/tmp/ce-rss-repeat.jsonl`.
  These are scratch locations; the tables above are the retained record.
- Worktrees: `/private/tmp/bender-compact` (this branch, base build),
  `/private/tmp/bender-ce-{isa,isag,geo,pace}` (branches named above),
  `/private/tmp/bender-ce-{i8,cells}` (detached at master, flag builds).
