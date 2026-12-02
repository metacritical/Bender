# Native AOT parity campaign

AI-authored working tree under the user's direction. `b19f49801` is the
published starting point. The previous experimental image was **already
native AOT**. Its [eight-workload panel](../../bench/micro/matrix-index/suite-results.md)
is historical context, not the control arm for this campaign.

- [x] **0. Establish the baseline.** Verify the selective executable against
  the archived build hash and confirm the two explicit VM-fill refusals.
  Compare every new candidate with its own same-build baseline.
- [ ] **1. Eliminate scalar buffer preparation in large matrix multiply.**
  - [ ] Add a bounded operation consuming the existing RNG stream, writing
    native binary64 directly; zero the full destination before DGEMM.
  - [ ] Verify byte equality, the next RNG draw, invalid input and bounded
    service. Check both million-element inputs and the entire product.
- [ ] **2. Reduce per-element overhead in matrix statistics.**
  - [ ] Use contiguous binary64 storage and bounded ordered product kernels.
    Keep block layout, RNG and original accumulation order.
  - [ ] Compare both trace vectors at all 1,000 trials and both final
    statistics; check scheduling and special-value cases separately.
- [ ] **3. Score both experiments.**
  - [ ] Build baseline, fill-only, small-matrix-only and combined native AOT
    executables; one Julia control. Verify all eight answers and print bytes.
  - [ ] Counterbalance whole-suite launches, one at a time; separate warm
    rows, process cost and offline build time. Publish individual-arm results
    and regressions. Keep a library/port win distinct from compiler lowering.
- [ ] **4. Other rows, in dependency order.**
  - [x] Validate Mandelbrot point-by-point and quicksort on entire identical
    input vectors before changing representation or recursion. The
    [untimed witness](../../bench/micro/aot-parity/vector-check.py) compared
    VM and AOT bytes, Julia's 546-point matrix, both full 5,000-element
    sorts (uniform and duplicate-heavy) and Fibonacci inputs 0–20. This does
    not change the timed port or claim a speedup.
  - [ ] Profile recursive call frames; prototype guarded self-linkage for
    Fibonacci before extending it to quicksort. Preserve overflow, stack
    checks, dynamic fallback and interruption semantics.
  - [ ] Use matched Mandelbrot output to test register-resident arithmetic.
    For pi, general scheduling safety must precede any production adoption
    of the closed-fixture continuation.
  - [x] Separate base-16 formatting and parsing on the same stream; test
    direct decimal formatting into the print buffer against every output byte.
    The [native AOT text experiment](../../bench/micro/aot-parity/text.md)
    reduced the full-suite print row in all six blocks.

Each optimization earns an integration decision only after correctness,
service behavior and same-build timing. Do not change the canonical
benchmark, compiler defaults or ABI to make a panel pass. This tree is
separate from the frozen Benchmarks Game campaign.
