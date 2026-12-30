# Seeded state-machine checks

The AI-authored [`stateful` module](../lib/bender/spec/stateful.ben)
compares an implementation with a model after every operation. A trial
starts with two fresh states. Its fixture stores just the operation
sequence, so replay needs the same machine definition and contract ID.

## Example: a one-place slot

Run this example with `BENDER_PATH="$PWD/lib"` from the repository root.
The implementation intentionally
returns the wrong value when the slot is emptied.

```bender
(import bender.spec.stateful :as st)
(import bender.spec.tester :as t)

(def slot
  {:operations [:put :take]
   :init-model (fn [] false)
   :init-actual (fn [] @[])
   :requires (fn [full op] (= full (= op :take)))
   :model-step (fn [_ op] (if (= op :put) [true nil] [false 42]))
   :actual-step (fn [items op]
                  (case op
                    :put (do (array/push items 42) [items nil])
                    :take [items (- (array/pop items) 1)]))})

(def result (st/check slot :contract-id :slot/v1 :seed 0 :trials 4 :steps 10))
(def smaller (result :shrunk))
(assert (= '[:put :take] (smaller :sequence)))
(assert (= 1 (smaller :step)))
(assert (= 42 (smaller :expected)))
(assert (= 41 (smaller :actual)))

(def bytes (t/export-fixtures (result :counterexample)))
(def saved (t/import-fixtures bytes))
(def rerun (st/replay slot saved :contract-id :slot/v1 :shrink-budget 0))
(assert (= smaller (rerun :failure)))
```

## Machine contract

- `:operations` is an ordered tuple or array of 1–64 concrete choices.
  Include arguments in the operation, for example `[:push 7]`. Use values
  supported by the nested fixture codec. Membership uses encoded bytes,
  including tuple kind. Each callback gets its own copy of an operation.
- `:init-model` and `:init-actual` are zero-argument factories. Allocate new
  mutable state on each call. The runner cannot isolate globals, captured
  mutable objects, files or external services.
- `:model-step` and `:actual-step` take `(state operation)` and return a
  two-element tuple `[next-state observation]`. A mutable implementation
  can return the same state object. Include any state invariant you want
  to test in the observation. Only observations are compared.
- Optional `:requires` takes `(model-state operation)` and returns a truthy
  value when the operation is legal. Leave the model unchanged. Optional
  `:compare` takes `(actual-observation expected-observation)` and defaults
  to `deep=`.

Use deterministic, terminating callbacks. Generation and admission can run
the model multiple times. A callback error during generation propagates to
the caller. During replay, admission errors are reported as `:exception`
with phase `:requires`; errors running the machine have phase `:call`.

## Generation, replay and limits

`st/check` combines `st/fixtures` and `st/replay`. To keep all trials,
call `(st/fixtures slot :contract-id :slot/v1 :seed 0)` separately and
save the result with `t/export-fixtures`. `:contract-id` is a required
nonempty keyword, symbol or string. Change it when the contract changes.

| Option | Default | Range |
| --- | ---: | --- |
| `:seed` | 1 | 0–2147483647 |
| `:trials` | 100 | 1–10000 |
| `:steps` | 20 | 1–256 per trial |
| `:shrink-budget` | 100 | 0–100000 probes; 0 disables shrinking |

Generation draws a starting position from a local seeded RNG at each step.
It scans the choices cyclically once and takes the first enabled operation.
The order affects sampling probabilities. If none is enabled, the sequence
ends. The product of trials and steps cannot exceed 100000. Generation
charges up to 64 MiB of encoded choices, including rejected draws. The
tester also enforces its nested fixture size, depth, node and shrink limits.

`st/fixtures` calls `t/from-rows` with one tuple of operations per argument
row. `st/replay` reads the saved sequences directly, with at most 10000
rows, 256 operations per row and 100000 operations in total before
shrinking. It rejects unknown operations. It checks all preconditions on
a fresh model before starting the implementation. Empty or illegal rows
are skipped; zero accepted rows yield `:no-accepted-tests`.

`st/replay` uses `t/replay` with `:shrink-all true`. Shrinking tries
deleting blocks of operations and simplifying values within the domain.
Each probe must still pass admission and reproduce the failure class.
The search is greedy; a different operation may expose a mismatch, and
the resulting sequence may have further reductions.

The report counts sequences in `:tested` and `:skipped`. On a mismatch,
`:trial` identifies the first failing row. `:failure` includes the original
`:sequence`, `:step`, `:operation`, `:expected` and `:actual`. Both indices
start at zero. `:shrunk` describes an improvement if found; `:counterexample`
holds the best failing row as an exportable fixture. A passing run covers
only the sampled sequences.

Run the [regression suite](../test/suite-spec-stateful.ben) from the
repository root with `BENDER_NO_PROFILE=1 build/bender test/suite-spec-stateful.ben`.
