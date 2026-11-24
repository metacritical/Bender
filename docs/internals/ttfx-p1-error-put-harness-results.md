# P1 CALL1 errors and PUT effects: scratch interpreter evidence

AI-authored scratch instrumentation and experiments under user direction. **No candidate executor was built or compared; this is not an executor readiness gate.** The source archive is clean HEAD `c8a1e933a854b31628a32b65af86822c44fd9d1b`. [JSON](ttfx-p1-error-put-harness-data.json) contains the complete scratch patch, harness, raw baseline/mutant output, snapshots and relative signatures. Other concurrent workspace changes were not used.

## Method and boundaries

The prior [state harness](ttfx-p1-state-harness-results.md) targets the exact twelve words at PCs 44–55. This extension matches those words again and changes live slot values **at dispatch**, preserving the actual P1 bytecode, call/PUT handlers and rest of the fixture. These are injected fixture variants, not separately compiled source programs. N=1, timeslice disabled, one first-occurrence injection per process. At PC 50, injected C functions deliberately check arity, check argument type, or panic; another variant replaces the callee with a number. These exercise ordinary CALL1 fallback, not the unmodified native-wrapper guard itself. At PC 51, receiver/index/value registers are injected; growth uses index 11 in an original nine-element array. Negative/type index tests set value 77 so an early write is visible. There is no synthetic allocation failure.

Snapshots are taken before the effect and at `bender_panicv` before longjmp, or immediately after successful `bender_put` while the handler's resume flag is still set. The panic hook observes the original caller frame plus current frame, active slots, pending args and caller slot bytes; it is not a parked-fiber or externally observed post-unwind state. It does not capture a separate signal enum: these injected panic paths are error signals, corroborated by process exit and text. Raw bytes include pointers and variable timing; cross-process checks use within-run relative slot/array comparisons, structural fields, exact error lines, and exact output except `seconds=` and diagnostic lines. Baselines were repeated and checked; complete first-run stdout/stderr are in JSON. The receiver error overwrites the only observed receiver register, so the original array cannot be inspected in that case. The hook's successful PUT count measures entry to `bender_put`, not an independent side-effect trace.

## Interpreter observations

All nine processes exit 1. At PC 50 pre-effect caller frame=4, start=top=19, no pending args. CALL1 pushes its argument before fallback. For the three injected C functions the error probe sees caller saved PC=50, current C frame=19, start=top=24, active slot 0 equals the original r7, unchanged caller slots and array, flags `0xf0008`. Noncallable error instead remains current frame=4, start=top=19. Exact errors:

| Variant | Error text |
|---|---|
| C arity | `arity mismatch, expected 2, got 1` |
| C type | `bad slot #0, expected number, got "wrong"` |
| C panic | `P1 deliberate call error` |
| noncallable | `expected string, symbol, keyword, array, tuple, table, struct or buffer, got 0` |
| PUT receiver | `expected array, table or buffer, got 42` |
| PUT negative index | `expected integer key for array in range [0, 2147483646), got -1` |
| PUT wrong index type | `expected integer key for array in range [0, 2147483646), got "wrong"` |

Each error appears twice in stderr in this build, along with source traceback; stdout is empty for the seven immediate failures. For PUT failures the handler has committed caller PC=51 and set `RESUME_NO_USEVAL`: flags change from `0xf0008` to `0x20f0008`, current/caller frame=4, start=top=19, pending args empty, slots unchanged. For both invalid indices the array's nine entries remain unchanged at the observed panic boundary.

Array PUT accepts an arbitrary Bender value, so a value-type failure **at this array PUT** is not available: inserting the string `"stored"` succeeds and changes array element 0. The fixture subsequently fails when formatting it as a number (`bad slot #1, expected number, got "stored"`). Growth to index 11 succeeds, count changes 9→12, elements 9 and 10 are nil and element 11 is the original numeric value. The fixture subsequently fails formatting the first nil (`bad slot #1, expected number, got nil`). Those later errors are not PUT errors. Successful-store snapshots are before the handler clears the resume flag, not after retirement. Complete observed output, including the inherently variable timing line, is retained in JSON.

## Real scratch VM mutations

Environment-selected faults modify actual interpreter handler behavior in the scratch build, not merely a model. Two wrong-commit cases detect saved caller PC 50→51 and 51→52; the former uses C arity panic and the latter invalid array index. An early unintended write to index 0 before the invalid-index PUT is detected by pre/error array difference; it models premature effects, **not** a faithful implementation of every possible early-commit bug. Duplicating the actual `bender_put` call is detected for growth and string-value cases by runtime invocation count 1→2. Both stores are idempotent here; final array contents and output alone do **not** expose duplication. No abstract setter with non-idempotent effects was tested. Faults were injected in the interpreter, not in a candidate executor. Five mutant comparisons were detected; this is not comprehensive mutation coverage.

## Reproduce

Unpack `git archive c8a1e933a854b31628a32b65af86822c44fd9d1b` into a fresh `$TT_ROOT/src`. Extract JSON `patch` to a file and apply with `patch -p1` in that directory; extract `harness` to `$TT_ROOT/harness.py`. Run `make -j8 CFLAGS='-O2 -g -DTTFX_ERROR_PROBE'`, then `BENDER_NO_PROFILE=1 build/bender --aot bench/ttfx-kernels/p1.ben --native --no-auto-pgo -o "$TT_ROOT/p1"`. From the original checkout run `TT_ROOT="$TT_ROOT" TT_ORIGINAL="$PWD" python3 "$TT_ROOT/harness.py"`. The harness records the original checkout's HEAD, so verify it is the stated commit. This is a diagnostic build; instrumentation adds allocations, logging and register injections. It does not establish GC-root correctness, out-of-memory behavior, byte-identical full output, post-unwind state, abstract setter effects, arbitrary VM states, or independent candidate equivalence.
