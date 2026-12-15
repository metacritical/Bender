# Bender to-do list

AI-maintained. The priorities and the order of work are the project owner's. Items are ticked as they land, and each ticked item records its master commit.

Every performance item is measured against the quiet panel at `c1c493ca2` (2026-12-13). Results are reported in raw milliseconds against Julia's fastest run, not ratios carried over from older panels. When the machine is loaded, merge decisions use instructions retired.

Legend: `[x]` done · `[~]` partial · `[ ]` not started

Grouping (owner, 2026-12-14):
- **1. Goose table** stands on its own and is finished first.
- **2. Analysis and profile-driven compilation** is one cluster: static analysis, PGO, AOT, JIT and profile-driven code generation all feed each other.
- **3. Native code generator** can largely proceed on its own; it consumes cluster 2's facts when they exist.

## 1. Goose table (first)

Independent now:
- [x] #1 Compact / inline small arrays (`6fe06423a`)
- [x] #4 Type-driven compact layouts, closed after measuring (`8eb7cc0c8`)
- [x] #5 Arena page return (`31703a613`)
- [x] #6 Fiber stack windows / shrink (`9678ab1ae`)
- [~] #7 Scoped arenas: design merged (`6ab5f94aa`, docs/internals/goose-scoped-arenas-design.md). Compiler-marked loop scopes, bulk reset of young pages at scope exit, compile-time allowlist + barrier check + exit check; automatic. Expected binarytrees −3 to −5% instructions, −10 to −20% time. Implementation waits for G1 Step 5 (same marking cost) and a rerun of the probe; kill if binarytrees gains <3% instructions and <8% quiet time.
- [~] #8 Narrow index links: design merged (`6ab5f94aa`, docs/internals/goose-narrow-index-links-design.md). Measured: per-node cost is ~30× C today, so link width is not yet on the critical path.
  - [ ] Form A, automatic 32-bit record links (+ 24 B / 40 B size classes): deferred until #2 step 9 lands; build only if generated code shows ≥4% cycles.
  - [ ] Form B, index pools: folded into #3 `defcolumns`; a library feature, not used in the binary-trees panel rows (rules forbid custom pools).
- [x] G4 Allocator: premise was stale (slow path ≈1.4% of binarytrees at `3204a7773`, not 12%). Landed bounded bump-before-holes for young births (`9588c13bc`): binarytrees −1.3%, merkletrees −1.1% instructions, RSS at parity (unbounded form rejected: json-serde RSS +43%). Real allocation cost now: out-of-line `bender_gcalloc_inline_charge` ≈9% and `_tlv_get_addr` for `bender_vm` ≈4% in native code → #13 / G1 Step 2.
- [x] G5 lru spent ≈13% in the cross-owner write barrier: its long-lived tables sit on owner-0 pages from the hybrid phase (correct shared branch); the cost was two out-of-line generic page lookups. The barrier now reads slab state once and resolves arena pages inline (lru −6.3% instructions; merged `f9388f4e0`).
- [~] G1 Nursery pages + bump allocation (design rev 2 reviewed and merged `473fb2dc0`)
  - [x] Step 1a + Step 1: unlisted young pages, bulk reset, promotion in place (merged `c5ced4c0c`). Instructions vs master: binarytrees native −9.7%, lru native −4%, merkletrees native −3.2%, every other row flat.
  - [x] Follow-up: verify-only assert that no listed bump lands on a young page (`5dbcab772`; `-DBENDER_GC_ALLOC_VERIFY`, zero cost otherwise).
  - [x] Follow-up: fallback (non-arena) young pages past the reserve cap are freed (`5097742f3`).
  - [x] Step 2 + #13 (`93fdd9c70`): per-class young top word, young births are a bump + header with no counters/TLS (page-exact accounting via `bender_young_sync`, GC schedule unchanged); native code bumps 1..8-element arrays inline through `NfCtx.ytop`. binarytrees native −14.3%, merkletrees −12.0% instructions; trees RSS +1.4/+1.8%. Review items from the G4 review fixed (`5614cc487`, `ddc17eae9`, `b70173473`, `ef8a9c15c`).
  - [~] Step 3a (tables/funcenvs young) on branch `perf/gc-g1-step3a` (`a2e621240`), NOT merged: neutral A/B and it exposes the pre-existing `suite-native-fiber` test 17 weak-key failure. Step 3b (buffers, abstracts) not started.
  - [~] Step 5 generational (design rev 2 reviewed, `docs/internals/gc-generational-step5-design.md`): 5.0–5.3 landed with no behaviour change (`194ea8a30` header bits, `5a79fc986` barrier fixes + raw-store audit, `7a17b147b` remembered log + native `mkscr` logging + literal ABI guard, `e5eb5d24f` verifiers V1/V2 + mutants); lru −2.2% instructions. 5.4 landed (`33b12062f` generational minors + old objects at majors, `663a128a1` cheaper majors, `a00fb5228` remembered-log cap = max(64 Ki, old_blocks) after K5 fired on the 1M wave, review fixes `881737aff`..`ccd2b30c6`; independent Opus review, full verifier make test, ASan gc suites, K5 gates all green): instructions total 0.9875, tree rows −4..−12%, short micro rows +2..+7% (fixed cost of the first major tenuring the boot heap, analysed in design C.12); peak RSS unchanged until 5.6. Next: 5.5 (aging minors) → 5.6 (trigger; RSS should fall) → 5.7. Follow-up (b): tenurable proc handles / abstracts without gcmark.
  - [ ] Step 4 (proc/strict fibers) after Step 5.
  - [ ] Follow-ups: Step 0 marker TLS hoist; inline native births for tuples/records; cache `top` across births; ~~`suite-native-fiber` test 17~~ fixed (`4e8a3b7f0`: majors no longer mark the stale cross-fiber remembered set `xfb` as roots; Opus-reviewed safe). Step 3a still fails `suite-process-heaps.ben:44` (fresh-claim owner attribution for young-born tables).
- [~] #13 Top-pointer caching: per-class `young_top` + inline native bump landed with G1 Step 2 (`93fdd9c70`); caching `top` in a register across several births not done.
- [ ] G2 Minor-time reclamation + finalizer timing
- [x] G3 (`make test-run-vm-inline`, part of `make test`; clang only) Guard against inliner flips in `run_vm`: an allocator fast-path change twice made clang stop inlining a helper (`bender_gcalloc_fast*`, `bender_check_can_resume`), costing 4–5% instructions in `--native` images. Add an instruction-count or symbol check.
- [~] #2 C-layout records (`defrecord`), 9 of 10 steps done
  - [x] step 10: record versions of binarytrees, merkletrees, lru and nbody, alongside the current versions (merged `1d38d34a1`; `bench/micro/extended/records-compare.sh`). Records cut memory 20–35% on the allocation-heavy rows. Instructions vs current, native: binarytrees 0.967, merkletrees 1.364, lru 1.038, nbody 13.0 (the native tier refuses record params/returns and loops, so record nbody runs as bytecode).
  - [ ] Follow-up (diagnosed 2026-12-14): records cost 1.37× interpreted but ≈4.2× native on merkletrees: every record field read/write in function-level native code exits to the VM (`bender_native_container_call_fast` rejects abstract; `put` likewise). Fix: emit the `record_fast.c` probes (as loop executors already do) in native-gen-frame/ops, native-spec, native-inline, native-helper-body, loop-executor-call. Prerequisite of step 9.
    - [x] Agent-implemented on `perf/native-record-probes`: the shared native helpers (`bender_native_container_call_fast`, `bender_native_table_get_fast`, `bender_native_table_put_fast`) take the record probes, so every emitter benefits; the light tier builds records at tail calls `(Name a b ...)` (`bender_record_native_ctor_admit/new`). Native instructions at bench size: binarytrees-records 38.9G→16.4G, merkletrees-records 70.2G→29.0G, lru-records 149.9G→102.1G. Gate: `test/suite-native-record-frame.sh` (in `make test-native-record`).
    - [x] (records step 9 C3) Non-tail record construction in the light tier: `lru-put`'s `(Entry ...)` is "call of an unresolved callee", so lru-records native (102.1G) stays above interpreted (91.9G). Needs the callee proven a record type (thunk binding analysis) so non-record calls do not become boundaries.
  - [ ] step 9: native typed field reads (needs 3.B1): record-typed params/returns in the native ABI, `:f64` field access in loops (needs B2 for nbody's loops)
    - [x] Step 9 C1–C5 + C7 landed (`e11608eef`, `432554e94`, Clojure-style refactor `f11e88e4f`, docs `66a2511fa`; design §8): static site tables for constant-keyword field reads/stores in light frames and loop executors, non-tail/tail constructors through module bindings (`lru-put` now light), inline young record births (GC-owned shape). Native A/B (interleaved minima): binarytrees-records 16.39G→11.78G, merkletrees-records 28.54G→17.29G, lru-records 99.60G→76.71G, nbody-records 355.6G→169.6G; array ports and all other rows unchanged, RSS unchanged. C5's micro kill criterion fired (217 vs ≤120 instructions/iteration; residual is the boxed loop executor) — kept: VM-exact, tested, net positive. `(:field r)` keyword-callee sites not covered.
    - [ ] C6: strip `:rec` receivers for nbody-records (plan in design §8.2; 169.6G now, target ≤33G).
    - Design (AI-authored, reviewed): `docs/internals/records-step9-design.md`. Probes: field access, not construction, is the gap; nbody needs record receivers in the existing loop strips, not B2 (AoS array variant 27.70 G).
- [~] #3 Packed columns: only measured (explicit user code on parked `experiment/goose-memory-phase5` @ `15ffa1af4`), nothing on master. `defcolumns` design written (`docs/internals/defcolumns-design.md`: a defrecord of tvec columns, builder/`push!`/`freeze`, pure Bender in `lib/bender/columns.ben`, index pools = #8 Form B); its 7 open questions are settled with the doc's defaults (owner delegated technical decisions 2026-12-14; pool variants only as separately labelled extra benchmark variants); not built

Need a slice of another cluster (do the minimal local version inside the Goose work, generalise later):
- [ ] #11 Escape analysis / object elimination: local (intraprocedural) escape analysis first; whole-program version is 2.S5
- [ ] #9 Destination passing + safe deopt: the deopt mechanism is shared with 2.P3
- [ ] #12 Compact closure captures: local dead-capture removal first; full version is 2.S6
- [~] #10 Bounds-check elimination: whole-nest loops done; general BCE uses 2.S4 ranges

## 2. Analysis and profile-driven compilation (one cluster: static analysis + PGO + AOT + JIT)

Static facts (handoff for a separate agent: `docs/internals/static-analysis-handoff.md`):
- [~] S1. Whole-program control-flow analysis (0-CFA, then selective k-CFA): known call sites become direct calls; single-target calls are inlined. Stage 1 diagnostics landed (`164bf58cf`, design `docs/internals/static-analysis-design.md` CLEAR after review): flow-insensitive 0-CFA target sets in `tools/sa-cfa.ben`, walk ⊆ S1 invariant holds on all probed ports/fixtures, gains concentrate in idiomatic code. Consumer switches (inliner/executor predicates from S1 sets) and selective k-CFA pending (Stage 3/4).
- [~] S2. Interprocedural type and shape inference over data: fixed-length arrays and tuples, record types, table key sets, element types, nil-unions (`node | nil`). Replaces the number-only `tools/infer.ben` limits. Design approved (same doc); verdict census landed (`65e96f96a`, `tools/sa-types.ben`): lru/sha256/binarytrees 0 abi-ready, merkletrees nil-mixing slot confirmed. Powerset engine in progress.
- [ ] S3. Polyvariant specialisation: copies per argument-type combination, size budget, generic fallback.
- [ ] S4. Range and integer-width analysis (general BCE, u32/i32, overflow-free loops).
- [ ] S5. Escape and lifetime analysis, whole-program (stack / scalar replacement, region and arena inference).
- [ ] S6. Closure analysis: lambda lifting, closure flattening, dead-capture removal.
- [ ] S7. Effect and purity analysis (reordering, CSE and LICM across calls).
- [ ] S8. Alias and mutation analysis (never-mutated arrays and tables as immutable or unboxed layouts).
- [ ] S9. Interprocedural constant propagation and dead-code elimination.

Profile facts (handoff for a separate agent: `docs/internals/pgo-handoff.md`):
- [x] P1. Ordinary runs record reusable profiles; the third build of unchanged sources uses PGO automatically (merged `8ce584543`).
- [x] P2. Cache keyed by a content hash of every source, plus the compiler/tools version and target triple (merged `8ce584543`).
- [~] P10. Cheap profiling, target +10–15% instructions. Phases A/B landed (`8d3c91de8`, `b1dd8d2e6`) and Phase C covers light-frame, continuation, and known-call boundaries through `50e0cd8fa`. At runtime `83d2ec789`, matched AOT collection overhead was +72.50% on binarytrees, +48.74% on LRU, and 2.490× geometric mean over 11 extended workloads. Profile admission of helper-bearing strips is the largest measured gap (opensimplex and SHA-256); require exact nested-call evidence and original-PC exit handling before lifting it. Fix the exact-prefix weight and periodic-site sampling bias, and compare downstream decisions. See `docs/internals/pgo-cheap-profiling.md` for the full paired results and path counters.
- [~] P3. The JIT reads (design note in docs/internals/pgo-auto.md) and updates the same profile data.

Idiomatic code must be as fast as imperative code (owner, 2026-12-14):
- [ ] I1. Idiomatic Clojure-style ports of every extended benchmark (`let`, `reduce`, `->>`, `doseq`, lazy seqs, destructuring, tail calls; no `var`/`set`/`while`) as first-class ports next to the imperative ones; measure the gap per row.
- [ ] I2. Close the gap in the compiler: `doseq`/`dotimes`/`reduce` over `range` become counted native loops; `map`/`filter`/`->>` chains fuse into one loop (moved up from E2); closures passed to `reduce`/`map` are inlined (S1, S6); `if-let`/destructuring cost nothing.
- [ ] I3. Rewrite the existing benchmark ports, tests and examples Clojure-style once I2 closes the gap (part of E3).

Using the facts (AOT and JIT alike):
- [ ] P4. Speculation with guards plus safe deopt to the VM, guided by static and profiled types, including arrays and records. Shares deopt with Goose #9.
- [ ] P5. Profile- and analysis-driven code generation: unboxing, inlining, specialisation choices.
- [ ] P6. C-level PGO: clang `-fprofile-generate`/`-fprofile-use` from the same training runs.
- [ ] P7. Analysis and profile results feed both AOT and JIT through one interface.
- [~] P8. Eight-row panel verifies two replayable observations, cache publication, and installation on the third build before measuring beside the hard no-JIT cold column. Extended per-entry training remains open.
- [ ] P9. Compare against Stalin and SBCL: port a few benchmarks to Stalin if a working build exists; track SBCL in every panel.

## 3. Native code generator

- [~] B1. Native code for ALL functions. Design rev 2 reviewed and merged (`e78277038`); the probe measured −41.5% instructions on binarytrees. Step 1 (light-frame native calls) merged (`f9388f4e0`) after `make test`, golden and an Opus review (one defensive selection fix; nits open: tail `array/new-filled` skips its GC gate, `native_traced` count leaks on GC of traced fns, no ABI guard on `frame_contract`, `NF_DEPTH_MAX` C-stack headroom on Windows).
  - Tagged-value calling convention for any/unknown/array/table/nil-mixed parameters and returns.
  - Inline fast paths: array index, record field, bump allocation, tag checks. Runtime calls for the rest.
- [ ] B2. Native main loops with preemption polls that resume in the VM ("loop requires resumable VM quantum polls").
- [ ] B4. Inlinable runtime: array/table/allocation fast paths visible to clang, via headers or LTO. Measure first.
- [ ] B6. Unboxed values: u32 and bit ops (sha256), raw string byte reads, record fields in registers.
- [ ] B7. Pattern detection: copy/fill/reduce loops become `memcpy` or vectorised C.
- [ ] B8. Remaining refusals: "branch condition is number not bool" and "slot mixes nil/long/array".

## 4. Measurement and infrastructure

- [x] D0. `--no-auto-pgo` native binaries profiled every run unless `BENDER_NO_PROFILE=1` was set (binarytrees 42.3 G vs 24.8 G instructions). Pre-existing; panels set the variable. Fixed (merged `24ae61f10`).

- [ ] D1. Add the real Benchmarks Game set (fasta, binary-trees, mandelbrot, revcomp, k-nucleotide, regex-redux) to the Julia panel.
- [ ] D2. Re-profile the slow programs after every step (sampling plus `native-skip` reasons).
- [ ] D3. Parallelise `test-executors` (about 110 minutes today).

## 5. Remaining earlier items (last)

- [ ] E1. Library follow-ups: sort on tuples; quoted `'[[0 0]]` keys not matching `[x y]` in tables; `println` alias and `;;` comments (question for the owner); `suite-aot-size` EAGAIN flake.
- [ ] E2. Progressive lazy seqs (chunks 1, 2, 4 … about 64; overshoot at most 2×); `->>` pipeline fusion; `defapi` / `script-env` / `sandbox-env`.
- [ ] E3. Clojure-style rewrite of all self-hosted code (tools, `boot.ben`, linalg), file by file, with byte-identical goldens and at most 3% slower compiles.
- [ ] E4. Bug tickets: AOT `use` x/ prefix; upvalue frame PC off-by-one; proc protect + ev/give; gc-stats under verify arena 0.

## Owner decisions

2026-12-13:
- AOT build time and binary size are not a constraint. Parallelise builds and trim later, for example the three JIT variants.
- Keep correctness under redefinition. `def` constants get an identity check at attach time; `var`/`:redef` bindings keep a per-call guard.
- Native functions stay ordinary functions (`(type f)` is `:function`). The `%boxed` wrapper route is retired.
- GC: nursery pages + bump allocation (G1) first.
- Merge a step if the overall result is net positive, even if one row is slightly slower.

2026-12-14:
- Regrouped into three clusters (above). The Goose table is finished first.

## Order of work

Dependency order (2026-12-14):
1. Merge B1 Step 1 (already implemented; it unblocks Goose #2 step 9 and makes later Goose measurements reflect native code, not the VM).
2. G3 inliner guard early, so every following runtime change is checked for `run_vm` inliner flips.
3. Goose (updated 2026-12-14; done today: G3, G4, G5, B1 Step 1, G1 Step 2 + #13, G1 Step 5.0–5.3, #2 native record fields + step 9 C1–C5): G1 Step 5.4–5.7 (generational minors; brief from the 5.0–5.3 review) → G1 Step 4 → #7 scoped arenas → G2 (with Step 3b) → #2 step 9 C6 (nbody record receivers) → #3 `defcolumns` → #8 Form A (only if ≥4% cycles) → #11 → #12 → #10 → #9.
4. Goose #2 step 9 (needs B1).
5. Goose items with local analyses: #11 (local escape), #12 (local dead captures), #10 (local ranges); #9 builds the shared deopt mechanism that P4 reuses.
6. Cluster 2: S1–S3 with P4, then P3, P5–P7, then S4–S9, P8, P9.
7. Cluster 3: B2, B8, B6, B4, B7 alongside, consuming cluster 2's facts.
8. Measurement items as needed; E last.

### Current ticket (2026-12-15)

**G1 Step 5.5 — minor tenuring.** AI-authored work on `perf/gc-g1-step55`,
in `/private/tmp/bender-pgo-admission`, based on local `master` `7fdc7aa3c`.
The candidate combines Opus-authored `ccec31a9c` with the cursor baseline
at `71b6d8815`. Fixture `68be52fa1` checks cursor closure, promotion and
remembered-set removal after a late child survives solely through its
parent. All eight arena / stamp-log / generational combinations passed.
Matched instruction/RSS results, ASan and kill-switch evidence are in
`docs/internals/gc-generational-step5-design.md` C.14. Carry the JSON
RSS increase and parked-process RSS recheck into Step 5.6.

After 5.5, finish the Goose sequence above, starting with 5.6 and 5.7.
Then finish S1/S2 fact validation and P10 recording before qualifying
additional PGO consumers. Close extended P8 when its per-entry replay is
verified. Keep Benchmarks Game and equivalent million-process measurements
separate from the micro and extended panels.
