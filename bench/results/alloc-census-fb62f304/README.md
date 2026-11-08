# Allocation census at fb62f304 (G-pre for the Goose-derived memory work)

The question this answers: **what does Bender allocate, from where, and how
long does it live?** It ranks G0 (C-core scratch arenas), G1 (per-lane
reserved arena), G3a (non-escaping constructor tuples/structs) and the lane
P3 work in [goose-derived-design.md](../../../docs/internals/goose-derived-design.md).
Before this census, the only per-type count covered the spawn path
([alloc-census-probe.patch](../../../tools/alloc-census-probe.patch)).

## Method

- **Probe:** [alloc-census-general.patch](../../../tools/alloc-census-general.patch),
  applied to a worktree at `fb62f304` and built with
  `make -j12 CFLAGS="-O2 -g -DBENDER_ALLOC_CENSUS"`. The main tree was not touched.
  - **Exact for every allocation:** `bender_gcalloc` count and bytes by type and
    size class (the 8 slab classes plus "large", >512 B on the malloc path) and by
    *last-dispatched opcode* (`BENDER_SITE_TICK`).
  - **Also exact:** allocations made while a compilation is active, and every
    `bender_malloc` / `calloc` / `realloc` / `free` call (payload traffic:
    array/table/buffer storage, value stacks, closure-env copies, scratch).
- **Sampled, 1 in 8 by pointer hash:** a 16-frame backtrace, interned into sites
  and symbolized with `nm` after removing the ASLR slide, plus one lifetime
  record per object.
  - Pointer-hash sampling keeps the free path lock-free for unsampled
    pointers.
  - The lifetime clock is the VM thread's **global** collections (global
    minor plus major).
  - A GC object dies at its **sweep verdict** (before quarantine), not at the
    later drain.
- **Lifetime buckets** (`analyze.py`):

  | bucket | GC objects | payloads |
  |---|---|---|
  | young | sweep death after surviving 0 global collections | freed by owner deinit, ≤1 collection elapsed |
  | surv1 | survived 1 | owner deinit, 2 elapsed |
  | old | survived ≥2, no major | owner deinit, ≥3 elapsed |
  | major | survived ≥1 major | same |
  | expl0 / expl1 | explicit free (refcount/abstract paths) with 0 / ≥1 collections elapsed | explicit C free with 0 / ≥1 collections elapsed; **expl0 = transient C scratch** |
  | realloc | — | storage version ended by a realloc (growth churn) |
  | live | live at VM teardown or process exit | same |
  | scoped0 / scoped1 | death in a scoped (fiber/process) sweep | — |

  **"Short-lived" = young + expl0 + scoped0:** freed before surviving any
  global collection.
- **Overhead (same binary, census off vs on):**

  | workload | off | on |
  |---|---:|---:|
  | ttfx decrypt | 1,113 ms | 1,087 ms (noise) |
  | ttfx scattered | 270 ms | 311 ms (+15%) |
  | wave lanes0 100K | 58.8 s | 62 s (+6%) |

- **Run settings:** `BENDER_NO_PROFILE=1` everywhere. The host was in normal
  interactive use; these are **counts, not timings**.

## Workloads

| id | what | how |
|---|---|---|
| (a) `tests` | 24 representative `make test` suites (array boot buffer compile corelib destructure ev fiber-capture gc-stress lazy marsh math multimethod parse peg pp proc specials string struct table tuple value vm), one process each, plus the child processes they spawn | `run-census.sh` |
| `tests-nolazy`, `tests-lazy-only` | the same, split: suite-lazy alone is **71% of all test allocations** (3.0M of 4.2M, [per-suite totals](raw-exact/tests-per-suite-totals.txt)) | per-suite reruns |
| (b) `ttfx-decrypt`, `ttfx-scattered` | ttfx janet-port CLI frame loop, 22×78 text, seed 42, `--bench` (1,554 and 176 frames). The frozen game in `current-game-aot-pgo-66192cee` is a raylib GUI, so the headless ttfx loop stands in for the frame-loop workload | `bin/ttfx-cli.ben` |
| (c) `strings` | `string/format`, buffer building, `string`/`describe`, split/join, `print` into a buffer: 20K iterations | [workloads/strings.ben](workloads/strings.ben) |
| (d) `wave100k-lanes0`, `wave100k-lanes4` | `bench/cross-runtime/wave.ben 100000`, `BENDER_LANES=0` and `=4` | |
| (e) `compile-boot` | every top-level form of `src/boot/boot.ben` compiled and run into a fresh `make-env`, 20× | [workloads/compile-boot.ben](workloads/compile-boot.ben) |

## Headline numbers

"Payload" = `bender_malloc`/`calloc`/`realloc` traffic. The `tests` and
`tests-lazy-only` payload MB is dominated by one realloc pathology (see
Finding 1). All percentages are of GC allocation **count** unless marked as
bytes.

| workload | GC allocs | GC MB | payload calls m/c/r | payload MB | top types | short-lived % obj/bytes | live at exit % | survived a major % |
|---|---:|---:|---|---:|---|---|---:|---:|
| tests | 4.22M | 177.1 | 2.03M/58K/985K | 328,747 | function 30, funcenv 29, tuple 17 | 62/52 | 17 | 21.9 |
| tests-nolazy | 1.20M | 70.7 | 824K/58K/542K | 167 | string 30, buffer 19, symbol 17 | 42/28 | 57 | 0.4 |
| tests-lazy-only | 3.01M | 106.4 | 1.21M/1K/443K | 328,590 | function 40, funcenv 40, tuple 20 | 69/69 | 0 | 30.6 |
| ttfx-decrypt | 4.50M | 180.2 | 4.46M/1K/130K | 403 | array 96, tuple 2, buffer 1 | 95/82 | 5 | 0.0 |
| ttfx-scattered | 441K | 24.7 | 251K/1K/102K | 49 | tuple 54, array 27, buffer 5 | 66/57 | 34 | 0.1 |
| strings | 428K | 23.0 | 205K/21K/220K | 38 | string 47, buffer 23, tuple 5 | 86/82 | 14 | 0.0 |
| wave100k-lanes0 | 708K | 100.6 | 407K/101K/**412.84M** | 3,382 | abstract 28, tuple 14, table 14 | 0/0 | 100 | 0.0 |
| wave100k-lanes4 | 1.31M | 159.0 | 1.53M/101K/696K | 192 | abstract 31, tuple 23, function 15 | 36/23 | 64 | 0.0 |
| compile-boot | 894K | 65.9 | 1.44M/3K/600K | 216 | tuple 50, function 9, string 8 | 90/91 | 3 | 5.1 |

What each Goose-derived item could touch. These are upper bounds: short-lived
is necessary for stack or arena placement, not sufficient.

| workload | G3a ctor tuple/struct % (of those, % short) | MAKE_ARRAY % (short) | closures fn+env % | `tuple` fn % | G0 temp GC buffers % allocs / bytes | G0 upper bound % allocs / bytes | large >512 B |
|---|---|---|---:|---:|---|---|---:|
| tests | 0.4 (54) | 0.1 (38) | 57.5 | 14.2 | 5.3 / 4.0 | 21 / 21 | 5,466 (5.1 MB) |
| tests-nolazy | 1.4 (52) | 0.3 (37) | 1.9 | 0.2 | **18.7 / 10.2** | 40 / 24 | 5,398 (5.1 MB) |
| tests-lazy-only | 0.0 | 0.0 | **79.7** | 19.9 | 0 | 14 / 19 | 68 |
| ttfx-decrypt | 1.1 (87) | **96.2 (96)** | 0.1 | 0.0 | 0.6 / 0.5 | 1 / 6 | 1,685 (32.9 MB) |
| ttfx-scattered | **47.4 (74)** | **26.1 (64)** | 1.4 | 0.3 | 5.4 / 3.1 | 10 / 9 | 307 (4.6 MB) |
| strings | 4.7 (80) | 0 | 9.4 | 0 | **18.5 / 11.0** | 68 / 70 | 67 |
| wave100k-lanes0 | 0 | 0 | 28.3 | 0 | 0 | 0 / 0 | 67 |
| wave100k-lanes4 | 0 | 0 | 15.3 | 0 | 0 | 21 / 19 | 67 |
| compile-boot | **14.6 (98)** | 4.1 (99) | 10.8 | 3.5 | 4.3 / 1.9 | 26 / 23 | 5,707 (3.5 MB) |

- **G0 temp GC buffers** are the tight number: `bender_buffer(0)` used purely
  as scratch by `string`, `symbol`, `keyword`, `describe` (`corelib.c:325, 336,
  347`), `string/format` (`string.c:582`) and `expand-path`. Each call
  allocates one GC buffer plus its data block and drops both; JOP_MAKE_STRING
  already does the same job with a C-stack `BenderBuffer`.
- **G0 upper bound** counts every GC object allocated by C code (not the VM's
  own constructor opcodes, not the compiler) that dies short-lived. It
  includes legitimate short-lived *results* such as split strings or parser
  tuples, so it is loose.
- **Payload G0 (transient C malloc/free with no collection in between, bucket
  expl0):**

  | workload | sampled payload blocks that were expl0 | main source |
  |---|---:|---|
  | compile-boot | 51% | compiler scratch: `bender_smalloc`/`srealloc` 740K calls, bytecode passes `movopt_full`, `optimize_for_analysis`, `regalloc_clone` |
  | ttfx-scattered | 28% | |
  | tests-nolazy | 24% | |
  | wave lanes4 | 16% | spawn marshal scratch: `bender_smalloc` 756K, `bender_buffer_init_impl` 686K |

## Findings

1. **The single-VM wave is O(N²) in GC marking, and the census found the
   site.**
   - Lane-off wave at 100K ran 58.6 s with the census off (62 s on), against
     0.57 s with 4 lanes.
   - It made **412.8M `realloc` calls** (4,128 per proc; 4.14M at 10K =
     414 per proc, so the cost is quadratic).
   - All of them come from `bender_drain_env_queue` (gc.c:468 at HEAD, the
     realloc at gc.c:488). It is reached through `bender_mark_fiber` inside
     the completion `bender_collect_fiber_minor` (ev.c:2825).
   - Each completion minor marks the whole remaining chain through captured
     closure envs. On lane 0 a local handle is the `BenderProcess` itself, so
     the chain reaches every downstream fiber.
   - The drain grows its queue **by exact size, one realloc per absorbed
     env**, a constant-factor amplifier on top of the quadratic walk.
   - The same site writes the 328 GB of realloc bytes in suite-lazy (long
     thunk chains).
   - This is the cost P3a (skip the completion minor for unattached procs)
     removes. Geometric growth of the drain queue is a one-line independent
     fix. **Not fixed here** (read-only on src/).
2. **Almost nothing survives in frame loops; short-lived objects dominate.**
   - ttfx decrypt: 95% of objects die before surviving a global collection.
     96% of all allocations are `MAKE_ARRAY` (`@[...]` literals in the frame
     loop), each with a separate malloc'd data block: 4.33M payload mallocs
     from `run_vm`, i.e. **2 allocations per array**.
   - ttfx scattered: 47% constructor tuples (74% short), 26% `MAKE_ARRAY`.
   - Bump/region placement of constructor results is therefore the biggest
     lever for the frame loop, and it has to include **arrays**, not only
     tuples and structs.
3. **Global minors almost never run.**
   - Collections across all single-fiber workloads: 0-5 global minors against
     2-112 majors, plus scoped minors. Fiber nursery pressure routes to scoped
     fiber minors (vm.c maybe_collect) and the rest waits for majors.
   - "Survived 1 collection" therefore usually means "survived a major". The
     young-generation machinery does little for single-fiber programs, which
     is consistent with the earlier 3% GC share of the game profile.
4. **Closures are the dominant allocation in closure-heavy code.**
   - suite-lazy: 80% function plus funcenv; each `CLOSURE` that captures
     allocates both.
   - Env detach copies are the top payload site in `tests` (1.2M,
     `bender_env_detach`, fiber.c:835).
   - This is G3c's target (closure classification / env elision), not G3a's.
5. **The wave allocates almost nothing short-lived per hop; it is spawn
   objects.**
   - Live at exit: 100% (lanes0) and 64% (lanes4).
   - With lanes4, 21% of allocations are routed-spawn and unmarshal
     temporaries (`bender_proc_spawn_routed`, `unmarshal_one`). Their payload
     is marshal scratch: smalloc plus buffer init, 16% transient.
   - G0 applies to the routed spawn path. G3 does not apply to the wave at
     all.
6. **Large objects are rare but carry bytes.** Over 512 B, the malloc path:
   1,685 allocations but 32.9 MB in ttfx decrypt (frame buffers), and ~5.5K in
   tests and compile. A G1 page-run allocator matters for bytes, not counts.
7. **Compilation is a scratch-arena workload.** compile-boot is 90% short-lived
   GC objects. Half of its payload blocks are malloc/free pairs with no
   collection in between (`smalloc`, bytecode passes). That suits a per-compile
   watermark arena (G0b).

## Files

- `run-census.sh`: the workload runner (run from the patched worktree root; `TTFX_DIR` selects the ttfx checkout).
- `analyze.py`: merges `RUNDIR/<workload>/census.tsv.<pid>` and writes `summary.json`, `summary.md` and `sites-<workload>.tsv`.
- `summary.json`, `summary.md`: per-workload aggregates, including top sites and top payload sites.
- `sites/sites-<workload>.tsv.gz`: the symbolized site tables. Columns: kind, type, last opcode, compiling, immediate frame, first non-allocator frame, entry frame, estimated count and bytes, the 10 lifetime buckets (**sampled counts, not scaled**), and the 5-frame path.
- `raw-exact/<workload>.tsv`: every exact-counter line per process (H/T/O/C/P rows). The raw sampled S rows are not kept: they hold unsymbolized addresses for a deleted build.
- `raw-exact/tests-per-suite-totals.txt`, `raw-exact/runs.txt`.

## Caveats

- The opcode is the *last dispatched* on the thread. Allocations inside
  cfunctions read `CALL`/`TAILCALL`; host-side allocations (parser,
  unmarshal) read `(none)` or a stale opcode. The backtrace path is the
  authoritative site.
- Lifetime uses this VM thread's global collections as the clock. Scoped
  sweeps are separate buckets. Cross-thread frees (rare) are attributed to the
  freeing thread.
- A sampled GC record overwritten by a new birth at the same address counts as
  an explicit free (`stale` in the H row; 0 in every run here).
- `tests` mixes suites. Use the `tests-nolazy` / `tests-lazy-only` split before
  drawing conclusions about "general code".
