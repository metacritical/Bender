# Bender to-do list

AI-maintained. The priorities and the order of work are the project owner's. Items are ticked as they land, and each ticked item records its master commit.

Every performance item is measured against the quiet panel at `c1c493ca2` (2026-12-13). Results are reported in raw milliseconds against Julia's fastest run, not ratios carried over from older panels.

Legend: `[x]` done · `[~]` partial · `[ ]` not started

## A. PGO that actually gets used

Current state:
- Auto-PGO already binds a profile to the exact source bytes.
- A profile only becomes reusable after an explicit `--pgo "args"` run. Ordinary runs only write diagnostic sidecars.
- Freshness also relies on mtime.
- The cache is not keyed by compiler version.
- The JIT does not read the profile.
- The panel builds with `--no-auto-pgo`.

Tasks:
- [x] A1. Ordinary runs record reusable profiles (merged `8ce584543`). After two runs of unchanged sources, the third build uses PGO automatically. No `--pgo` flag and no high run-count threshold.
- [x] A2. Key the cache by a content hash of every source, plus the compiler/tools version and the target triple.
  - A changed source means re-profiling.
  - A compiler upgrade recompiles from the same observations.
  - A change to the profile format means re-profiling.
- [~] A3. The JIT reads (design note in docs/internals/pgo-auto.md) and updates the same profile data.
- [ ] A4. The profile drives code generation: speculation types (B3), unboxing, inlining, and clang `-fprofile-use` (B5).
- [ ] A5. Add a PGO column to the panel: run, run, then measure the third build, next to the cold column.

## S. Static analysis (Stalin-style whole-program analysis, with the VM as the safety net)

- [ ] S1. Whole-program control-flow analysis (0-CFA, then selective k-CFA): which closures each call site can reach.
  - Known call sites become direct calls.
  - Single-target calls are inlined.
- [ ] S2. Interprocedural type and shape inference over data, not just numbers:
  - fixed-length arrays and tuples, record types, table key sets, element types;
  - nil-unions (`node | nil`) as first-class types.
  - This replaces the single-pass number-only `tools/infer.ben` limits.
- [ ] S3. Polyvariant specialisation: separate function copies per argument-type combination, with a size budget and the generic copy as fallback.
- [ ] S4. Range and integer-width analysis: drives bounds-check elimination (C#10), u32/i32 arithmetic (B6) and overflow-free loops.
- [ ] S5. Escape and lifetime analysis (feeds C#11, C#7 and C#9): stack or scalar-replace non-escaping objects; region and arena inference for trees.
- [ ] S6. Closure analysis: lambda lifting, closure flattening, and dead-capture removal (feeds C#12).
- [ ] S7. Effect and purity analysis: which calls allocate, raise, yield or mutate.
  - Enables reordering, CSE and LICM across calls.
  - Enables safe dropping of pure reads.
- [ ] S8. Alias and mutation analysis: which arrays and tables are never mutated after construction, so they can be treated as immutable or unboxed layouts.
- [ ] S9. Interprocedural constant propagation and dead-code elimination over the whole program.
- [ ] S10. Analysis results feed both AOT and JIT. Guards plus deopt (B3) cover anything the analysis cannot prove.
- [ ] S11. Compare against Stalin and SBCL: port a few benchmarks to Stalin if a working build exists, and track SBCL in every panel.

## B. General native tier + native code quality

- [~] B1. Native code for ALL functions. Design rev 2 is reviewed and merged (`e78277038`). The Step 1 probe measured −41.5% instructions on binarytrees. Step 1 implementation is in progress.
  - Tagged-value calling convention for any/unknown/array/table/nil-mixed parameters and returns.
  - Inline fast paths: array index, record field, bump allocation, tag checks. Runtime calls for the rest.
  - Order: design doc, then strong-model review, then implementation.
- [ ] B2. Native main loops with preemption polls that resume in the VM. This fixes "loop requires resumable VM quantum polls".
- [ ] B3. Speculation with guards plus safe deopt to the VM, guided by profiled and inferred types, including arrays and records. Shares the deopt half with C#9.
- [ ] B4. Inlinable runtime: array/table/allocation fast paths visible to clang, via headers or LTO. Measure the gain first.
- [ ] B5. C-level PGO: clang profile-generate/profile-use from the same training runs.
- [ ] B6. Unboxed values: u32 and bit ops (sha256), raw string byte reads, record fields in registers (scalar replacement).
- [ ] B7. Pattern detection: copy/fill/reduce loops become `memcpy` or vectorised C.
- [ ] B8. Fix the remaining refusals: "branch condition is number not bool" and "slot mixes nil/long/array".

## C. Goose table (13 items)

- [x] #1 Compact / inline small arrays (`6fe06423a`)
- [x] #4 Type-driven compact layouts, closed after measuring (`8eb7cc0c8`)
- [x] #5 Arena page return (`31703a613`)
- [x] #6 Fiber stack windows / shrink (`9678ab1ae`)
- [~] #2 C-layout records (`defrecord`), 8 of 10 steps done
  - [ ] step 9: native typed field reads (needs B1)
  - [ ] step 10: record versions of binarytrees, merkletrees, lru and nbody, alongside the current versions
- [ ] #11 Escape analysis / object elimination (S5, after B1)
- [ ] #9 Destination passing + safe deopt (the deopt half is B3)
- [ ] #7 Scoped arenas
- [ ] #8 Narrow index links
- [ ] #13 Top-pointer caching (with the native bump allocator)
- GC track, chosen by the owner on 2026-12-13 to run alongside B:
  - [~] G1 Nursery pages + bump allocation (design rev 2 reviewed and merged `473fb2dc0`): young objects allocated by pointer increment, reclaimed in bulk at minor collections. Includes #13.
    - [x] Step 1a + Step 1: unlisted young pages, bulk reset, promotion in place (merged `c5ced4c0c`). Instructions vs master: binarytrees native −9.7%, lru native −4%, merkletrees native −3.2%, every other row flat; coro-prime-sieve back to master after the resume-check inline fix.
    - [ ] Follow-up: verify-only assert that a strict/proc fiber never bumps onto a young page (`gc_alloc_fast.h` non-plain path).
    - [ ] Follow-up: return young pages outside the arena (Linux fallback) beyond the reserve cap; today they are retained up to the peak count.
    - [ ] Steps 2–5 per the design.
  - [ ] G3 Guard against inliner flips in `run_vm`: twice an allocator fast-path change made clang stop inlining a helper (`bender_gcalloc_fast*`, `bender_check_can_resume`), costing 4–5% instructions in `--native` images. Add an instruction-count check (coro-prime-sieve, merkletrees, binarytrees native) or a symbol check that these helpers are not out-of-line calls in `run_vm`.
  - [ ] G2 Minor-time reclamation + finalizer timing: free dead young objects during minor collections. Part of G1's minor collector, or straight after it.
- [ ] #12 Compact closure captures (S6)
- [~] #10 Bounds-check elimination: whole-nest loops done; general BCE not done (S4)
- [~] #3 Packed columns: measured and merged; the `defcolumns` API is not built

## D. Measurement and infrastructure

- [ ] D1. Add the real Benchmarks Game set (fasta, binary-trees, mandelbrot, revcomp, k-nucleotide, regex-redux) to the Julia panel.
- [ ] D2. Re-profile the slow programs after every step (sampling plus `native-skip` reasons).
- [ ] D3. Parallelise `test-executors` (about 110 minutes today).

## E. Remaining earlier items (after A, S, B and C)

- [ ] E1. Library follow-ups:
  - sort on tuples;
  - quoted `'[[0 0]]` keys not matching `[x y]` in tables;
  - `println` alias and `;;` comments (question for the owner);
  - `suite-aot-size` EAGAIN flake.
- [ ] E2. Progressive lazy seqs (chunks 1, 2, 4 … about 64; overshoot at most 2×); `->>` pipeline fusion; `defapi` / `script-env` / `sandbox-env`.
- [ ] E3. Clojure-style rewrite of all self-hosted code (tools, `boot.ben`, linalg), file by file, with byte-identical goldens and at most 3% slower compiles.
- [ ] E4. Bug tickets:
  - AOT `use` x/ prefix;
  - upvalue frame PC off-by-one;
  - proc protect + ev/give;
  - gc-stats under verify arena 0.

## Owner decisions (2026-12-13)

- AOT build time and binary size are not a constraint. Parallelise builds and trim later, for example the three JIT variants.
- Keep correctness under redefinition. `def` constants get an identity check at attach time; `var`/`:redef` bindings keep a per-call guard.
- Native functions stay ordinary functions (`(type f)` is `:function`). The `%boxed` wrapper route is retired.
- GC: nursery pages + bump allocation (G1) first, alongside B.
- Merge a step if the overall result is net positive, even if one row is slightly slower.

## Order of work

1. A1–A2 (PGO) and the B1 design, in parallel.
2. S1–S3 (flow analysis, shape inference, specialisation), feeding B1 and B3.
3. B2, B3, then C#2 steps 9–10, C#11 and C#9.
4. C#7, C#8 and C#13 (allocation), then the rest of C. B4–B7 and S4–S9 run alongside as they become useful.
5. E last.
