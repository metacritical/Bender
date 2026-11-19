# Exact-witness Mandelbrot AOT region proof

AI-authored implementation under user direction. Experimental emission requires `BENDER_NATIVE_PC0_ENTRY=1` and `BENDER_NATIVE_MANDEL_REGION=guard|resident`. Unset/other settings retain ordinary PC0 split, and fully disabled PC0 retains baseline emitted C. No runtime/opcode/JIT changes.

## Static contract

`tools/native-mandel-region.ben` checks all 23 decoded bytecode instructions and operands **and** all 23 encoded words, two-parameter fixed arity, 11 slots, no constants or nested definitions, exactly one captured environment, no local-environment exposure/variadic/struct/named arguments, and known harmless flags. It matches the actual benchmark function, not its name. Runtime native descriptor validation remains authoritative before this emitter-generated function is called. Arbitrary-PC entries use the untouched generic executor, never this region.

## Shared dynamic domain and fallback

Both arms share identical entry predicate: number-tagged cr/ci in closed [-2,2], excluding infinities and all NaNs through ordered bounds. Refusal executes untouched PC0 generic initialization and lowering. Initial zi,zr,i are +0.0 exactly as original LDI. Every loop-head reads the **live** captured environment, with original closure/environment guards and `bender_env_valid` side effects. The actual captured value is never hoisted or fixed to 50.

After the LDU commit, both arms require the freshly read capture to be number-tagged and in [0,2147483647]. Fractional bounds are allowed. Refusal publishes exact state then continues generic **L4**, before its tick/number checks, so fallback counts, PC and partial writes match. This extra range guard is work added relative to plain split; guard-only/resident have the same work. Invalid closure/environment exits at original L3 with no LDU tick/write.

## Finite induction, not just number inference

At entry zi=zr=i=+0.0. A continuing iteration has previous rounded square-sum <=4. Each rounded square is nonnegative, so |zi| and |zr| are bounded near 2; conservatively <=3 accounts for any rounding without relying on an exact-real inverse. With cr/ci in [-2,2], products/sums before next escape check are conservatively bounded by 20 in each updated component and <=800 for their squared sum; all are far below overflow. Therefore all generated arithmetic intermediates remain finite (no Inf-Inf, 0*Inf or tagged-NaN result issue), regardless of signed zero, rounding ties or subnormal behavior. The update order is exactly original: zr2,zi2,zr*zi,2*product,+ci,zr2-zi2,+cr,squares,sum,>4. Strict FP contraction is disabled and extended-evaluation targets (`FLT_EVAL_METHOD != 0`) take generic code.

The counter starts integer0 and increments by1 only while i<capture<=INT32_MAX, so at every continuing head it is a nonnegative integer <=INT32_MAX, exact in binary64. Fractional captures may result in ceil(capture) iterations, still <=INT32_MAX. Mutated capture is checked again each visit; even a decrease or nonnumeric value takes the exact corresponding comparison/fallback. No guard is inferred from hints alone.

## Publication and observability

Production `bender_native_poll` (vm.c:462) only loads auto_suspend, tests quantum and optionally decrements remaining; it does not collect, allocate, inspect frame slots or invoke user callbacks. Nevertheless resident materializes all 11 boxed slots **before every original poll**, before live environment validation, and before every normal/exceptional region return or generic transfer. Capture aliases into this frame therefore see current state. `bender_env_valid` may normalize an environment but cannot run arbitrary code or move the fiber stack. Backedge poll count, argument1 and interrupt PC21 remain original. Raw locals are not authoritative across arbitrary resume.

The resident arm uses explicit doubles for zi,zr,i and local boxed scratch slots, while guard-only writes the real frame at each original commit. This establishes only a C representation distinction: **linked data flow must determine actual residency**. Publishing/reloading and ABI spills may prevent cross-backedge register residence; no claim follows merely from declaring doubles. All scratch as well as loop-carried state is committed at observed seams. Six telemetry deltas and existing per-op retirement behavior remain original.
