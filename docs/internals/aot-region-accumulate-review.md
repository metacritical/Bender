# Bounded additive accumulation rule: independent review

This is an AI-authored (agent-generated) read-only review of the uncommitted
bounded-accumulation induction: `tools/native-region-accumulate.ben`, plus
edits to `tools/native-region-proof.ben` and `tools/native-region-emit.ben`.
The reviewer did not run any builds or tests.

**Verdict: CLEAR-WITH-CONDITIONS.** I found no soundness defect in the
theorem as implemented. The conditions below cover packaging, evidence, and
missing adversarial coverage.

## Soundness argument as implemented

- **Iteration bound.** In additive mode, `cmp == header`. `proof.ben:51`
  allows only captures before the comparison, and `accumulate.ben:36` refuses
  any capture in `[header, latch]`. The counter starts at exact 0
  (`proof.ben:75`) and is written once, as `addim c c 1`. The increment
  dominates the latch, and the true edge dominates the increment
  (`loop.ben:90-94`). The bound slot is guarded to `[lo, hi]` with
  `0 <= lo <= hi <= INT_MAX`. The guard sits in the straight-line prefix, and
  the bound slot is not written between the guard and the latch
  (`accumulate.ben:23-29`). Together these give at most `ceil(hi) = n`
  iterations.
- **Writes per accumulator.** Each accumulator is written at most once on any
  header-to-latch path. The DAG max-count at `accumulate.ben:59-75` enforces
  this, and the only allowed write is `add/sub/addd/subd acc acc f`
  (`:37-41`). An accumulator is never read except as the left operand at its
  own write site (`:42-44`). `f` is never another accumulator (`:40`).
  Loop-defined slots, including slots that are overwritten later in the loop,
  are `top` at the header (`:47`). Because of that, any `f` that depends on
  carried state refuses with `:unbounded-contribution`.
- **Contribution bound B.** `B` is the maximum of `|lo|` and `|hi|` over every
  reachable write site of the slot (`:64`). A path that does not write the
  accumulator leaves it unchanged, so the bound still holds.
- **Rounding.** For every finite a and f, `fl(a ± f) = (a ± f)(1 + δ)` with
  `|δ| <= u`, because subnormal sums are exact. So
  `|acc_k| <= (1+u)^k (|acc0| + kB)`. For `k <= 2^31`,
  `(1+u)^k <= 1 + 2^-21`. The code computes `target` with at most three RN
  roundings and a factor of 4 (`:84`), so `R >= 3.99·S`, where
  `S = |acc0| + nB`. That bound holds even under directed rounding. The
  `n·2^-1074` term is redundant but harmless. The 1/(1−ku) factor is not
  implemented literally; the ×4 margin absorbs it.
- **Overflow refusal.** The rule refuses (`need`, not widen) when
  `n·B > 2^500` or `target > 2^500` (`:82`, `:85`). Since `R <= 2^500`,
  no infinities or NaN values can occur.

## Conditions

1. Add `tools/native-region-accumulate.ben` to `BENDER_INSTALLED_TOOLS`
   (`Makefile:76`). Without it, an installed `native-region-proof.ben` cannot
   load its import, and the opt-in region path fails. Also wire
   `test/suite-native-accumulation.sh` into a make target, next to
   `test-native-region-emit` in `test/native-pc0-entry.mk`.
2. Add a derivation note next to `ieee-norm-proof.md` that records the
   argument above.
3. Add adversarial tests. The current `overwritten` case does not exercise its
   intended check. The compiler drops the dead `add`, leaving only
   `movn 3 1`, so the refusal comes from the empty-candidate check at
   `accumulate.ben:19`. Required hand-assembled cases:
   - `add a a f` plus a `movn a x` write → `:accumulation-write`
   - two writes on one path → `:multiple-accumulations-per-iteration`
   - one diamond arm writes and the other does not; also assert that
     `contribution-bound` equals `max(|f1|, |f2|)`
   - `f` read from a slot that is written later in the body →
     `:unbounded-contribution`
   - cross-accumulator `f`, and `t = acc*k` read elsewhere
   - `add a f a`
   - bound slot written in the body; `ldu` in the header; bound guard with a
     negative `lo`; bound guard with a fractional `hi` (2.5 → 3 iterations)
   - the 2^500 boundaries for `acc0` and for `n·B`, just under and just over
   - a byte diff of the Mandel, shifted, and argument emitted C against `HEAD`
4. Gate the write-site override at `proof.ben:86` on
   `outgoing != :unreachable`. Move or duplicate the counter-initialization
   check into `accumulate/recognize`, which is public.
5. Recommended: narrow the norm→additive fallback (`proof.ben:55-58`) to the
   case where no norm pattern was found. Refresh the stale header-`LDU`
   comment at `accumulate.ben:21-22`.
