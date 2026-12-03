# Native AOT parity campaign

AI-authored working tree under the user's direction. `b19f49801` is the
published starting point. The previous experimental image was **already
native AOT**. Its [eight-workload panel](../../bench/micro/matrix-index/suite-results.md)
is historical context, not the control arm for this campaign.

- [x] **0. Establish the baseline.** Verify the selective executable against
  the archived build hash and confirm the two explicit VM-fill refusals.
  Compare every new candidate with its own same-build baseline.
- [x] **1. Eliminate scalar buffer preparation in large matrix multiply.**
  - [x] Add a bounded operation consuming the existing RNG stream, writing
    native binary64 directly; zero the full destination before DGEMM.
  - [x] Verify byte equality, the next RNG draw, invalid input and bounded
    service. Check both million-element inputs and the entire product. Bulk
    fill won the matrix-multiply row in the first full panel.
  - [ ] Once the bulk arm is measured, separate packed RNG conversion
    from DGEMM again. The first bulk build still calls `ldexp` per draw;
    only consider exact power-of-two scaling if it saves time after the
    full RNG stream and floating-point contract are checked.
- [x] **2. Reduce per-element overhead in matrix statistics.**
  - [x] Use contiguous binary64 storage and bounded ordered product kernels.
    Keep block layout, RNG and original accumulation order.
  - [x] Compare both trace vectors at all 1,000 trials and both final
    statistics; check scheduling and special-value cases separately.
    The [library experiment](../../bench/micro/aot-parity/small.md) matched
    14,017 binary records including the six complete products per trial.
    Its queued peer interrupted an unfinished product, then the resumed
    result matched. The first full panel measured 466.7 → 68.5 ms; this
    is real progress but still about 22× Julia.
- [x] **3. Score both experiments.**
  - [x] Build baseline, fill-only, small-matrix-only and combined native AOT
    executables; one Julia control. Verify all eight answers and print bytes.
  - [x] Counterbalance whole-suite launches, one at a time; separate warm
    rows, process cost and offline build time. Publish individual-arm results
    and regressions. Keep a library/port win distinct from compiler lowering.
    See [first matrix panel](../../bench/micro/aot-parity/matrix-panel-1.md).
- [ ] **4. Other rows, in dependency order.**
  - [x] Validate Mandelbrot point-by-point and quicksort on entire identical
    input vectors before changing representation or recursion. The
    [untimed witness](../../bench/micro/aot-parity/vector-check.py) compared
    VM and AOT bytes, Julia's 546-point matrix, both full 5,000-element
    sorts (uniform and duplicate-heavy) and Fibonacci inputs 0–20. This does
    not change the timed port or claim a speedup.
  - [x] Profile recursive call frames; prototype guarded self-linkage for
    Fibonacci before extending it to quicksort. Preserve overflow, stack
    checks, dynamic fallback and interruption semantics. The
    [scratch proof](../../bench/micro/aot-parity/self-call/README.md)
    observed 21,889 native recursive calls and all 109 expected retries.
  - [x] Time guarded Fibonacci on normal quantum before widening admission;
    keep quicksort VM-only until typed mutation and recursion both pass.
    The prototype lost all nine warm blocks (859 µs vs 485 µs VM); do not
    promote it. Profile the retained frame, validation and return costs
    before choosing the next recursion optimization.
  - [x] Test register-resident Mandelbrot arithmetic in an
    [exact-shape bench-only witness](../../bench/micro/aot-parity/mandel-register.md).
    No runtime or emitter change. For pi, general scheduling safety must
    precede any production adoption of the closed-fixture continuation.
  - [x] Time the verified Mandelbrot shape independently; do not apply its
    result to the whole suite without scoring that executable.
  - [x] Separate base-16 formatting and parsing on the same stream; test
    direct decimal formatting into the print buffer against every output byte.
    The [native AOT text experiment](../../bench/micro/aot-parity/text.md)
    reduced the full-suite print row in all six blocks. The follow-up
    eliminated `snprintf` for bare integer specifiers: 0.146 → 0.101 ms
    parsing, 14.984 → 5.613 ms printing in identical-image AOT links.
- [ ] **5. Iterate until the parity gate, then run the trampoline wave.**
  - [x] Rerun with the same runtime containing the bare-integer formatter
    and with `--direct-print`, so one executable earns the combined numbers.
    [Ten blocks](../../bench/micro/aot-parity/integrated-panel-1.md) confirmed
    the multiply and whole-process wins; the other seven rows still lagged.
  - [x] Profile time in small-matrix preparation, ordered arithmetic,
    polling, native call boundaries and VM park/re-entry. Compare kernels
    that vectorize across independent outputs without changing a dot
    product's operation order. Keep current charging as the control.
    The source computes 21 million multiply/add pairs per matrix-statistics
    call; at one charge per pair, the 200-credit schedule alone implies
    more than 100,000 quantum boundaries in a single continuously runnable
    fiber. Measure that cost rather than assuming SIMD will erase it.
    [Attribution](../../bench/micro/aot-parity/small-diagnostic.md) found
    SIMD improved the metered diagnostic only 66.8 → 63.6 ms; input
    preparation alone was 17.7 ms. The no-meter result is not scored.
  - [x] Batch the same normal generator without changing its RNG stream,
    rounding, complete products or bounded interrupt service. Packing is
    unchanged. The [exact fill](../../bench/micro/aot-parity/normal-prep.md)
    cut suite statistics 67.854 → 53.794 ms in all six paired blocks.
  - [ ] Separate reusable buffers, kernel loops and VM service costs in
    the prepacked replay. Don't use changed polling budgets as a win.
    - [x] [Matched Julia kernel](../../bench/micro/aot-parity/ordered-replay.md):
      all 6,000 full products and both traces matched exactly, with
      prepacked replay at 5.96 ms Julia vs 48.30 ms metered Bender.
    - [x] [Bender workspace reuse](../../bench/micro/aot-parity/product-workspaces.md):
      54.63 → 52.27 ms matrix-only, not a suite score.
    - [x] Measure and reduce C-call and poll-reservation costs without
      dropping work or weakening interrupt service. [Metered amortization](../../bench/micro/aot-parity/matrix-calls.md)
      halved native calls (219,395 → 112,585) and cut matrix-only time
      56.7 → 42.9 ms in 12/12 pairs while charging one credit per product.
      It removes extra calls inside a quantum, not the roughly 105,000
      product-driven turns; it is still about 13.8× Julia's row.
    - [ ] Reduce VM/native re-entry cost. Same-credit poll batching on the
      fully-native pi loop lost all 12 pairs (K=128: +30%, K=200: +26%).
      Pi attribution (branch `perf/aot-pi-poll`) shows the 1.83× gap is
      handoff and codegen shape, not interpreter divides or FMA. Its
      reduced-credit arm (6.29 ms) is sensitivity only.
  - [x] Promote the verified Mandelbrot register-carry shape to an opt-in
    exact suite arm. [The arm](../../bench/micro/aot-parity/mandel-promote.md)
    matched all 546 points and the full witness with the original polls
    intact; defaults and ordinary `--aot` are unchanged. In the eight-arm
    panel the promoted arm cut the Mandelbrot row 0.188 → 0.1095 ms (16/16
    pairs, median ratio 0.574). The amortized matrix module on that same
    executable cut matrix statistics 57.33 → 43.84 ms (16/16 pairs, ratio
    0.760) and cost nothing on that row (median 1.002); process time fell
    575 → 491 ms (16/16). All eight rows stayed exact.
  - [x] Falsify the real-frame Fibonacci tier before committing to it.
    [Candidate A](../../bench/micro/aot-parity/self-call/frame-tier-a.md)
    took 183.25 µs vs 489.50 µs for the VM (8/8 pairs, ratio 0.374) with
    real frames and the original polls. The opt-in
    [integrated arm](../../bench/micro/aot-parity/self-call/frame-integrated.md)
    then cut the suite row 0.536 → 0.194 ms (18/18 pairs, ratio 0.365) on
    the same archive; the other seven median paired ratios were 0.995–1.009
    and every result stayed exact. It is still 8.0× Julia's 0.0242 ms and is one recognized
    shape, not a general tier.
  - [x] [Measure seeded quicksort](../../bench/micro/aot-parity/quicksort/README.md):
    2,145 recursive edges, 121,158 array reads; the duplicate fixture has
    1,768 edges. Prefilled sort took 2.251 ms; the original full wrapper
    took 2.406 ms. The stack sample favors partition dispatch over a
    frame-only experiment. Guarded self-call linkage stays rejected.
  - [x] Test [resumable numeric scans](../../bench/micro/aot-parity/array-scan/README.md)
    on the original sort and a feature-threshold loop. The historical
    cumulative quicksort row fell 2.309 → 1.775 ms (8/8 vs stock) and
    the threshold diagnostic fell 34.5 → 18.75 µs (6/6). Both full sort
    vectors and the VM park/peer gates passed. Writes and recursion
    remain ordinary operations. The backend is opt-in and image-local.
  - [x] [Ordinary shared-archive native AOT](../../bench/micro/aot-parity/array-scan/ordinary.md)
    removes per-image runtime compilation. The quicksort wrapper fell
    2.380 → 1.610 ms and the threshold search 36 → 27 µs (12/12 pairs).
    A separate conditional write loop fell 388 → 291 µs (8/8), including
    the normal barrier and post-PUT collection gate.
  - [x] [Packed feature batches](../../bench/micro/aot-parity/feature-batches/README.md):
    computation improved, but packing from records raised peak RSS and
    limited end-to-end gains. Test direct construction next.
  - [x] [Screen exact RNG scaling, matrix cursor carry, and decimal formatting](../../bench/micro/aot-parity/rng-scale/README.md)
    across the eight rows. Cursor carry improved matrix statistics in 12/12
    pairs with identical product credits and full output.
  - [ ] All eight must meet or beat Julia in a new comparable eight-workload
    AOT panel, with every independent work and output check passing. Repeat
    close comparisons; a ratio near 1 with unresolved direction is not a
    demonstrated win. Report startup and offline build separately.
    A confirmed parity run must also match output work across languages:
    materialize the Mandelbrot grid and whole sort, compute both
    matrix-statistics summaries, and force the full matrix product.
    Retain the historical harness as a separate trend control.
  - [ ] Only then run and report the trampoline wave with the candidate
    runtime, against its own reference and complete output/work checks.
    Existing historical wave receipts do not satisfy this step.

Each optimization earns an integration decision only after correctness,
service behavior and same-build timing. Do not change the canonical
benchmark, compiler defaults or ABI to make a panel pass. This tree is
separate from the frozen Benchmarks Game campaign.
