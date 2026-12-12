# Tree allocation and GC memory: Phase 5 (plan)

AI-authored planning note, written 2026-12-07 at the user's direction. **Status:
planned.**

**Position in the roadmap:**

- Phase 3: native performance. Its sub-phase 3k does the diagnosis groundwork for
  this phase; the GC policy part may be pulled into Phase 3 because 3 of the 11
  extended programs depend on it.
- Phase 4: device backends and autodiff groundwork.
- **Phase 5: this phase.**
- Phase 6: the interpreter JIT, the final phase
  ([plan](interpreter-jit-final-phase.md)).

**Goal (the user's):** "super extreme performance" on binarytrees and merkletrees,
in memory as well as speed, because Bender is meant for game programming. The
first target is to use less memory than the other garbage-collected runtimes; the
second is to get within a few times C.

## Where we are (measured 2026-12-07, binarytrees N=16, current master)

Peak memory (MiB) on the 6 December panel:

| Program | C | Rust | Java | JavaScript | Julia | Bender native |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees | 5.4 | 9.6 | 149 | 198 | 242 | **438** |
| merkletrees | 13.5 | 13.6 | 162 | 132 | 244 | **723** |

Time: binarytrees is 7.6× C, merkletrees 6.0× C.

What the 425 MiB peak is made of, from probes on `build/bender`:

| Probe | Result |
|---|---|
| Live data at the program's peak | about 400K nodes × ~55 B ≈ **22 MB** |
| Peak with the GC interval made 4× tighter (`gcsetinterval`) | 466 MiB: no better |
| 10M short-lived 2-slot arrays, each dropped at once | 19 MiB peak: fine |
| Live size per node: 2-slot array / 2-tuple / `{:l :r}` struct | ~55 B / ~74 B / ~151 B (C: a 16 B struct) |

**Conclusions:**

1. **About 20× is garbage that is not reclaimed in time.** The heap grows to about
   20 times the live data. The GC interval does not help, so the cause is the
   collection policy, not a setting. Likely mechanism (to verify): each tree lives
   long enough while being built and walked to survive a young-generation
   collection, so it is promoted. It dies right after, but the old generation is
   collected far too rarely, so dead trees pile up there. Plain churn of objects
   that die at once is handled well.
2. **About 3.5× is node size.** A 2-slot array costs ~55 B; tuples and structs cost
   more. A C node is 16 B.
3. **The benchmark port is not the problem.** It already uses the smallest node
   type Bender has. Rewriting it around special structures would be
   benchmark-specific tuning, which the project rules forbid.

## Work items, in order

### 1. GC policy for medium-lived data (the biggest win)

**Status (2026-12-08): done** on `perf/gc-promotion-policy`
([gc-promotion-policy.md](gc-promotion-policy.md)). The cause was not
promotion: minors freed nothing (dead blocks waited in the sweep quarantine
for the next major). Minors now reclaim; binarytrees 438 -> 109 MiB at equal
time, merkletrees 738 -> 150 MiB at +5.6% (the `free()` of per-node array
storage the old policy skipped; item 3 removes it).

- Measure first: young and old collection counts, promoted bytes, old-generation
  size over time, and time to reclaim a dead tree. Add a GC statistics probe if
  one is missing.
- Fix promotion and the old-generation trigger. For example, start an old
  collection based on bytes promoted since the last one, or detect objects that
  die soon after promotion. Keep the million-fiber design (per-fiber nurseries,
  non-moving) intact; see [the GC design](copying-nursery-design.md) and
  [module map](gc-module-map.md).
- **Expected:** binarytrees from ~430 MiB toward tens of MB, also faster. It helps
  every allocation-heavy program (merkletrees, lru, json) and games.

### 2. GC-managed C-layout structs (the user's idea)

`ffi/defstruct` (`src/boot/boot.ben`, around line 5483;
[native-memory.md](native-memory.md)) already builds C-layout structs with
offsets, accessors and direct native-kernel field access. Today:

- they are allocated with `calloc` and freed by hand (`Name/free`); **the GC
  cannot see them**;
- fields can only be C types (`:double`, `:float`, `:int` natively). A field cannot
  hold a Bender value such as a child node, so a tree cannot be built safely from
  them.

**The plan:** a GC-managed variant, with the same C layout but allocated on the
GC heap, plus a per-type layout map telling the GC which fields are pointers so it
traces them. Numeric fields stay raw and unboxed.

- A tree node becomes ~16–24 B like C's, freed automatically.
- Native code can read and write its fields directly, as AOT kernels already do
  for `ffi/defstruct` numeric fields.
- **Reuse:** the layout code in `ffi/defstruct`.
- **Needs design:**
  - the name and syntax (a plain `defstruct`/record form; keep the language
    small, see `docs/design-principles.md`);
  - mutability;
  - equality and hashing;
  - printing and marshalling;
  - type checks;
  - interaction with the write barrier.
- This is a general language feature, valuable for games well beyond this
  benchmark.

### 3. Compact small arrays

Store the elements of small arrays inline in the array object, instead of in a
separate allocation. That takes a 2-slot node from ~55 B toward 24–32 B, with no
code changes for users. Check growth (`array/push` past the inline capacity),
the native tiers' assumptions about `data` pointers, and marshalling.

### 4. Background GC work on a spare core

Do marking and sweeping concurrently on an efficiency core while the program runs.
That cuts both peak memory and pause times, which matter for games.

- The concurrency design must keep the exact poll and quantum semantics and the
  fiber model.
- Add a **GC pause histogram** (p50, p99, worst) as a standard report, for games.

### 5. Return freed pages to the OS

Major collections already return wholly empty arena units beyond the hot
reserve when the arena is enabled (default on supported non-ASan macOS
builds). Minor collections make empty pages available for arena reuse but do
not return them to the OS. A trim call reports units the OS accepted; this
is not a measurement of RSS or proof of immediate reclamation. On macOS,
reusable advice can affect physical footprint before process RSS reflects
it. Measure post-drop memory separately from the earlier peak and GC pauses.

The Phase 5 candidate fixes accounting when an OS trim call fails: it leaves
the units unmarked in arena metadata. The simulated refusal tests do not
assert that a failing OS call preserves every mapping (in particular,
`MAP_FIXED` failure behavior). This neither changes the trim defaults nor
adds a new reclamation policy. The AI-authored
`make test-arena-trim-accounting` fixture checks exact calls and pre-call
counters for 1-, 4-, and 16-page units, refusal and retry eligibility,
partial units, bitmap boundaries, the hot reserve, and reuse. It uses
synthetic backing so a reservation refusal cannot silently skip the test.
The ordinary arena, trim, and RSS suites passed with heap and GC verification
on macOS arm64. ASan/UBSan passed for the standalone fixture; a mutant that
ignores OS refusal fails it. The full Make suite passed on the isolated
arena branch. The user accepted the arena-only patch for integration after
a paired screen against `6fe06423a`: all output checks passed, and the worst
median slowdowns were 0.75% (micro), 0.69% (extended), and 1.74% (Benchmarks
Game), across 28 rows. This was not a quiet-window qualification: two rows'
upper screen bounds exceeded 3% (micro Mandelbrot and Game binary trees).
The AI-authored receipt and checksums are in
`build/goose-trim/panel-run.wrrul0/` in the locked `goose-memory-phase5`
worktree. The unrelated packed-column experiment was not integrated.

### 6. Goose-style data layout (added 2026-12-11 at the user's direction)

The user's "Goose mission" takes ideas from the Goose language
([notes](../goose-programming-language.md)): pack a structure and its small
nested data into one contiguous block, use arena or region allocation in place
of one heap block per node, and avoid pointer chasing. The other agent's
default-off inline8 work (`array-inline8-integration.md`) came out of it.
This session took the work over on 2026-12-11.

- Evaluate each idea and every existing candidate: inline8 on master,
  `perf/inline-small-arrays`, `agent/compact-geometry-320`, plus the documented
  co-allocation and compact-capture experiments. For each, ask whether enough
  benchmarks and tests exist to measure it, and what it does to peak memory,
  allocation counts and time.
- **Adoption rule (the user's):**
  - Merge an idea only once measurements prove it and it passes the gates.
  - It must keep native output bit-exact with the VM.
  - It must improve benchmarks, and no row may be more than 3% slower across
    the micro, extended and Benchmarks Game suites.
  - Merged ideas stay **enabled by default**.
  - Propose new ideas as well.
- Status: evaluation under way (branch `perf/compact-arrays-eval`).
- **Type-driven layouts (the user's idea, 2026-12-11):** inline8 and other
  fixed-shape layouts pay off once the compiler knows that an array's
  elements share one type.
  - With better type inference, the AOT compiler could store a proven
    homogeneous small array unboxed and packed. Two doubles would take 16 B,
    as in C, and native code could read them without type checks.
  - Building blocks already exist: the loop-strip and Tier-A type and range
    facts, and the `ffi/defstruct` layout code (item 2).
  - The inference must be sound, with a fallback to the boxed array when a
    value of another type is stored.
  - Evaluate after the compact-arrays timing round, with the same proof and
    adoption rule.
  - **Assessment (2026-12-12, AI-authored, read-only design review):** no new
    array storage flavour and no automatic promotion to tvecs or records.
    - On the 64-bit NaN-boxed build a number element already *is* its IEEE
      bits (`bender_nanbox_from_double`, `src/core/wrap.c`), so an all-number
      array is already a packed `double[]`. What packing would add is only
      the proof that every element is a number, which today costs one
      predicted branch per read in native strips.
    - The memory-heavy programs (binarytrees, merkletrees, lru, json-serde)
      use mixed nodes, which records (item 2, merged) already shrink. The
      homogeneous numeric arrays across the suites total about 5 KB, so
      there is no memory to gain.
    - Estimated time gain is about 1-5% per numeric program, inside the
      layout noise in [code-layout.md](code-layout.md). Earlier tvec ports
      of nbody, spectral-norm and nsieve were 2-3x slower outside admitted
      regions.
    - Kept open, gated: a compiler-only number proof at native-region entry
      (scan small receivers once, then read without per-element checks),
      built only if an upper-bound measurement (strips with the checks
      removed, test-only) shows at least 5% on two programs beyond the
      layout-probe spread. Whole-nest native regions with division and sqrt
      are the larger lever for nbody and spectral-norm, and come first.
    - inline8 stays a supported, default-off feature (user decision); narrow
      element storage for 8/16-bit targets is served by tvec `:u8`/`:u16`,
      buffers and record numeric fields.

### Considered and set aside

- **Compressing heap memory on a spare core (the user's question):** not a good
  fit. Live data would have to be decompressed on every access, and macOS
  already compresses idle pages at the OS level.
- **Compaction (moving live objects to remove fragmentation):** possible later if
  fragmentation shows up in measurements. It is hard while native code holds raw
  pointers into objects.

## Rules

- **General improvements only.** No benchmark-specific code. The vendored ports
  stay as they are, unless a new language feature (item 2) is adopted by idiomatic
  ports of *all* languages' equivalents.
- **Exact semantics:** native output stays bit-exact with the VM.
- **Cross-platform:** Linux, Windows and macOS; GCC, Clang and MSVC.
- **Automatic, not flags.**
- **Review gate:** every change passes the GC verification builds
  (`BENDER_HEAP_VERIFY`, `BENDER_GC_VERIFY`), the full test suites and an
  independent strong-tier review before merging.
- **Measure every step** with time, peak memory and the GC pause histogram, on
  binarytrees, merkletrees, lru and json-serde.
