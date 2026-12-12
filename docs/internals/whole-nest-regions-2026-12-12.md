# Whole-nest numeric regions: state and first increments (2026-12-12)

AI-authored (agent-implemented) analysis and changes on branch
`perf/whole-nest-regions` (base master 8eb7cc0c8). The task, priorities and
constraints came from the user's brief. All measurements are from one Apple
Silicon (arm64) machine shared with other agents' builds and test runs (load
2 to 15). Every A/B comparison below was run interleaved: each variant ran
once per round, in alternation, for 5 rounds, and the minimum and median are
reported. The first run of a freshly linked binary is 0.4 to 0.5 s slow on this
machine (first-exec penalty) and was discarded. Benchmark sizes are the
extended suite's `bench` sizes (bench/micro/extended/manifest.json).

## Current state on master (before these changes)

The 2026-12-07 gap analysis is out of date for the numeric programs. Master
already does what that analysis asked for:

- whole loop nests as single strips (tools/native-loop-strip-nest.ben);
- receivers written inside the region;
- division and sqrt with VM-exact IEEE results (strict FP, divisor register
  barrier, exact math cfuns evaluated in place);
- direct number stores without a barrier (NXLS_DIRECT_PUT);
- chunked poll reservations with in-place quantum refill;
- int64 range facts.

`BENDER_NATIVE_LOOP_STRIP_LOG=1` admits every hot loop of nbody (advance
2..66 and 7..64, 69..87; energy 3..50 and 24..48), spectral-norm (Au/Atu
1..18 and 6..15), sha256 (process-block 2..21, 24..69 and 80..142),
fannkuch-redux and opensimplex. The remaining refusals are in main or setup
loops that do not matter for time.

| Program | master native (s) | Julia (s, 6 Dec panel) |
|---|---:|---:|
| nbody | 1.51 to 1.57 | 1.02 |
| sha256 | 1.54 to 1.59 | 0.84 |
| fannkuch-redux | 0.60 | 0.83 |
| opensimplex | 0.72 | 1.04 |
| spectral-norm | 0.37 to 0.38 | 0.92 |

### nbody profile

The profile is from xctrace Time Profiler, top of stack, at master.

| Component | Share |
|---|---:|
| Pair-loop strip `nxls_nx_3_2` | 59% |
| Position strip `nxls_nx_3_69` | 15% |
| main's executor `nx_5` | 8% |
| Call path main -> advance (`bender_fiber_funcframe`, `bender_native_edge_call`, `native_call_enter_impl`, `native_ret_pop_impl`) | 12% |
| TLS and poll cache fill | about 2% |

Inside the strips, each array read costs:

- the element's NUMBER check;
- the index range check;
- the stack (JOP_CALL) condition;
- in innermost strips, a per-read chunk check.

These checks raise register pressure, so the seven array data pointers spill.

## Step 0: upper bound for removing element number checks (measurement only)

In this test the `bender_checktype(nxls_el_, BENDER_NUMBER)` read checks in
the generated strips were deleted from the emitted C. The C was then relinked
with the CLI's flags. This variant is not exact and was not committed.

| Program | with checks min/median | without min/median |
|---|---:|---:|
| nbody | 1.51 / 1.51 | 1.12 / 1.13 |
| fannkuch-redux | 0.60 / 0.60 | 0.55 / 0.55 |
| sha256 | 1.54 / 1.55 | 1.47 / 1.49 |
| opensimplex | 0.72 / 0.72 | 0.66 / 0.66 |
| spectral-norm | 0.37 / 0.37 | 0.30 / 0.30 |

After step 3 below, the same deletion on nbody gives 0.99 s, against 1.28 s
with the checks. That is below Julia's 1.02 s.

## Changes

1. **Reach reservation for every strip with body polls; call condition at
   entry** (`tools/native-loop-strip-nest.ben` reach-mode?,
   `native-loop-strip.ben`, `-array.ben`, `-call-emit.ben`).
   - Innermost strips with call1 reads, fma sites or inlined calls now
     reserve their body polls at the latch crossing, as nests already did.
     They no longer check the chunk once per read.
   - The JOP_CALL stack condition is checked once, first, at entry. This is
     exact because no strip touches the fiber stack, and an in-place refill
     writes no stack field and is declined when an overflow is pending.
   - Measured: sha256 1.54 -> 1.44 s, spectral-norm 0.38 -> 0.35 s and nbody
     1.57 -> 1.44 s, from the same run.
   - Code layout note: placing the stack test after the poll-view setup, rather
     than first, made the nbody pair strip about 10% slower. The cause is
     register allocation, so the test is emitted first.
2. **Inlined callee reads index with the key's int64 shadow**
   (`native-loop-strip-call-emit.ben`).
   - Before this change, a constant key such as sha256's
     `(masks (- 32 n))` was converted to a double and then bit-decoded on
     every read.
   - Measured: sha256 1.45 -> 1.30 s, opensimplex 0.72 -> 0.33 s.
3. **Literal-start header guesses and entry-proven index ranges**
   (new `tools/native-loop-strip-bounds.ben`).
   - Speculative header guesses come from an `ldi` that falls into the
     header, for example i = 0 and the literal bound 5.
   - In the speculative variant, a read or write of a fixed receiver drops
     its range check when the key's fact is within [0, hi] and the variant
     tested count > hi at entry. A failed entry test runs a checked twin
     (`_c`) instead.
   - Measured: nbody 1.45 -> 1.28 s; the other four programs are unchanged.

Net, master to tip. This final run was interleaved, 5 rounds, under load 19;
values are min / median in seconds.

| Program | master | tip | Julia |
|---|---:|---:|---:|
| nbody | 1.58 / 1.59 | 1.28 / 1.29 | 1.02 |
| sha256 | 1.61 / 1.62 | 1.30 / 1.32 | 0.84 |
| opensimplex | 0.74 / 0.75 | 0.34 / 0.34 | 1.04 |
| spectral-norm | 0.38 / 0.39 | 0.36 / 0.36 | 0.92 |
| fannkuch-redux | 0.62 / 0.63 | 0.61 / 0.62 | 0.83 |

All outputs are byte-identical to the suite's expected files. A tip nbody
image built end to end by the CLI times the same as the relinked one. Images
compiled with GCC 16 print the same output for nbody, sha256 and the new
fixture.

## What is left for nbody (about 0.26 s to Julia)

- **Element number checks (about 25%).** Removing them is a separate gated
  feature (step 0). An exact form scans each read receiver once at entry, at
  O(count) for small counts. A strip writes only numbers and no other code
  runs inside it, so after the scan every in-range element read stays a
  number for the whole activation. The scan must be re-run after an in-place
  refill, or the strip must be published at the refill.
- **The main -> advance call path (about 20%).** This is
  `bender_native_edge_call`, frame push/pop and the executor of main. It
  belongs to the VM/trampoline call path, which another agent owns. It was
  not touched here.
- **Two strip entries per call.** advance runs the pair nest and the position
  loop as separate strips. Fusing sibling loops into one region would save one
  entry and exit per call (5 to 8%).
- **Symbolic bounds.** Loops bounded by a parameter (spectral-norm's n,
  fannkuch's n) keep their range checks. Proving `i < n <= count` at entry
  needs symbolic facts in tools/native-loop-strip-range.ben.
