# Callable ARRAY regression

AI-authored guarded callable-ARRAY fast path and regression, ported under user direction onto master `203949d9` from the earlier agent-implemented branch `agent/vm-callable-array-52b24884` (based on `a14e8f13`).

## Registration and contract

`make test-callable-array` runs the shared callback/ARRAY source-order gate (`test/callback-refresh-source-order.py`) and the generated-source correspondence preflight (`test/callback-refresh-build-check.py`), compiles `test/c/test-vm-callable-array.c` against the matching generated amalgamation, then runs its ordinary 62-group contract. `make test` includes both this target and the registered 72-group callback fixture (`test-callback-refresh`). Counts describe case groups, not assertions.

The target follows `test-callback-refresh` compiler/configuration/native-ABI/link/RUN and assertion conventions (see `README-callback-refresh.md`): Python optimization is rejected, C assertions are enabled with `-UNDEBUG`, stale/full-amalgamation checks remain mandatory.

Production change: exactly seven added lines in `bender_method_invoke` (`src/core/vm.c`), after the receiver-index arity check: exact ARRAY plus `bender_checkint`, then conversion, then a nonnegative/`count` bounds guard, then the existing boxed element is returned. Every refusal falls through to the unchanged generic `bender_in` once. No CALL/TAILCALL refresh, dynamic IN, native emitter, API or signature change.

The source-order gate keeps all three callback-stack refresh assertions (CALL resolution, CALL non-function result→refresh→store, TAILCALL resolution) plus tail restore ordering. It replaces the historical correctness-only "no ARRAY optimization" scope sentinel with a positive whitespace-normalized contract for the receiver branch (arity → guard → conversion → bounds → load → single fallback). Three source-string negative checks remove each refresh in memory and require that refresh's specific assertion to fail; no altered VM is written, compiled or run.

## Coverage limits

The ordinary fixture covers valid/invalid numeric guards, arity, IN/CALL/TAILCALL result/error/PC agreement, destination aliases, boxed identity, mutation/growth/shrink, nonarray routing and ordinary abstract callback/reentry/GC/error counts. It does not deliberately relocate fiber stack backing; safe callback coverage comes from the 72-group fixture and the source-order assertions. Ordinary FP results/errors are the tested scope; no full-FENV equivalence is claimed.
