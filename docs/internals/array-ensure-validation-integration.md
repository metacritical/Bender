# Array ensure validation integration

AI-authored integration record under the user's optimization mission. This is a separate safety prerequisite, not an allocation optimization.

Reviewed source/test commit `82551fbd` and evidence-only commit `c8bcf6ff` were integrated by fast-forward from master `0b5e07ba` after the implementing agent stopped. No source/test conflict or resolution was needed; source parity with the fully verified revision was confirmed.

## Behavior

Actual array resizes now validate positive growth/request and sufficient, representable target bytes before realloc. Existing sufficient-capacity no-op remains first, public nonpositive-capacity errors remain, and valid positive growth/saturation remain supported. Realloc succeeds before publishing receiver state and resize pressure. Widened subtraction preserves defined unsigned pressure accounting; no global accounting-policy change, ownership/layout change, coallocation or native source change.

## Verification before integration

See `array-ensure-validation-verification.md` and `bench/results/array-ensure-82551fbd/`:

- Failing-first original bad allocator requests were intercepted before libc or mutation; no hazardous resize or out-of-bounds access executed.
- Normal test-equivalent192/192 and stock lane579/579 passed.
- Current native/N1/scratch/array ABI/marshal/capture/quantum and seven native configurations passed, including continuation5selected/emitted,86actualchains and conserved306total.
- Bounded fatal sanitizer phase73executions and9builds separately; all accepted command exits recorded. Known stack/leak exclusions, host64bit byte-overflow gap and modulo pressure limits remain explicit.
- Historical test-assumption and checker-metadata launch failures preserved separately from accepted counts.

## Parent integrated-master checks

On master `c8bcf6ff`, serially:

- `make -j1 all`: exit0, rebuilt array runtime.
- Array language suite69/69; existing report65/65 and inliner branch compile/execution regression: exit0.
- Generated a fresh current-source isolated C0 amalgamation/runtime, compiled the actual-source array C regression, reverified generation provenance and executed it: exit0. Public/direct invalid growth, no-op, positive growth, saturation interception, OOM atomicity, callback and GC assertions passed.
- Source/test diff against82551fbd: empty. Frozen three-file hashes match the reviewed record; source/docs whitespace check passed.
- Working tree clean before this note; no remote push.

Raw integration commands/results/logs remain at `tmp/array-ensure-integrated-master/`. Build SHA256 `b236cc901ccac523cbe8ff1f75e0927478513b1e092a79a03fda93139a929ed9`.

Full gates were not repeated by the parent; source parity plus rebuilt focused checks provide integration evidence. Profiling remained enabled for parent language tests; expected profile output and two binding-shadow warnings were retained.

## Next

Proceed to separately reviewed experimental private MAKE_ARRAY eight-element coallocation, preserving default C ownership/custom flags and public constructors. Count actual backing allocation reductions, spill/GC/slab/memory effects and output parity before importing any useful opt-in feature. This does not complete escape analysis, materialization, compact captures, destination passing, safe deoptimization, BCE or top caching; the overall goal remains active.
