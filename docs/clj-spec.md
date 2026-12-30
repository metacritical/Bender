# Structural parsing with `bender.clj.spec`

This AI-authored, opt-in library validates Bender values and parses **sequences
of data**. It is modeled on part of `clojure.spec.alpha`, not a Clojure runtime
or an EDN reader. The compiler does not evaluate the input forms.

```bender
(import bender.clj.spec :as s)
(import bender.clj.core :as clj)

(s/def :example/defn-args
  (s/cat :name symbol?
         :doc (s/? string?)
         :params (s/coll-of symbol? :kind clj/vector?)
         :body (s/+ clj/any?)))

(def tokens '(add "Adds two numbers" [x y] (+ x y)))
(def parsed (s/conform :example/defn-args tokens))
# {:name add :doc "Adds two numbers" :params [x y] :body [(+ x y)]}
(s/unform :example/defn-args parsed)
# [add "Adds two numbers" [x y] (+ x y)]

(s/explain-data :example/defn-args '(add 42 [x y] (+ x y)))
# The :path points to :params and :in points to token 1.
```

- `s/cat` names captures with keywords. An unmatched `s/?` field is omitted.
  `s/alt` tries branches in order and returns `[tag value]`. `s/*` and `s/+`
  capture repeated values into tuples. They try longer matches first but can
  give back tokens needed by later parts. A match must consume the whole input.
- `s/conform` returns `s/invalid` on mismatch; `s/valid?` tests the result.
  `s/explain-data` returns a diagnostic with a spec path (`:path`) and an input
  path (`:in`); `s/explain` returns a readable string. Both return `nil` for
  valid input. Predicate functions should be pure; their errors propagate.
- `s/unform` reconstructs the token sequence as a bracket tuple, not its
  original outer array or list type. A Bender struct cannot hold a `nil`
  field; use a tagged value or a non-`nil` sentinel if the grammar needs to
  capture `nil` by name. Custom `:into` conversions on `s/coll-of` are not
  automatically reversible.
- Prefer explicit qualified keywords such as `:example/defn-args` in the
  registry. `::` is not resolved using the importing namespace. Unregistered
  spec names are errors.

## Experimental source reader

The AI-authored `bender.reader` library uses Spec twice. A stack tracks open
delimiters. On each close, `s/cat` and `s/*` match the children, including
key/value pairs for maps. `deconstruct` then matches a selected function
form and returns its fields. Neither step evaluates code.

```bender
(import bender.reader :as reader)
(def forms (reader/read-all "(defn square [x] (* x x))"))
(reader/deconstruct (first forms))
# {:op defn :name square :params [x] :body [(* x x)]}
```

`read-all` returns an array. It handles lists, vectors, maps, mutable
collections, comments, quotes, dereference, short functions, discard and
splice. It delegates individual atoms and string decoding to the native
reader. Syntax errors report zero-based byte offsets. Reader conditionals
(`#?` and `#?@`) require `parse-all`. The experimental reader lacks
incremental input and tuple source maps. The compiler and REPL continue
to use the native reader.

`deconstruct` accepts simple single-arity `defn` and `defmacro` forms
with an optional docstring, or anonymous `fn` forms. Supply a bracketed
parameter list of symbols and at least one body form. The grammar checks
shape only; it does not resolve names or check arity. Unsupported shapes
raise an error. Quoted forms stay data.

**Migration:** Change `bender.clj.spec.alpha` imports to `bender.clj.spec`.
Use `s/invalid?` to test failures instead of comparing a literal keyword.
From a checkout set `BENDER_PATH="$PWD/lib"` when running the examples.

## Generated functional tests

The AI-authored `bender.spec.tester` compiles an argument Spec into a
bounded sequence of calls. Give it a trusted property or reference
implementation to check the behavior of a candidate, including one
written by an LLM. A return type alone cannot catch an incorrect formula.

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(def inputs (s/cat :x (t/integers -5 5) :y (t/integers -5 5)))
(defn candidate [x y] (- x y))
(def report (t/check candidate inputs :trials 121 :seed 42
              :ret int? :property (fn [[x y] result] (= result (+ x y)))))
(pp report)
# :pass? false, :tested 1, :failure {:args [-5 -5] :actual 0 :reason :property}
(apply candidate (get-in report [:failure :args]))  # replay
```

Replace `-` with `+` and the report shows `:pass? true`, `:tested 121`
and `:exhaustive? true`. In a test suite use `(assert (report :pass?))`.
`t/generate` takes the same argument Spec, `:trials` and `:seed` to
inspect the inputs without running the target.

- Use `s/tuple` or a fixed `s/cat` with one value Spec per argument.
  Registered keyword specs are supported. `t/integers` includes both
  endpoints within the signed 32-bit range. Small products run in full,
  varying the first argument fastest. For larger products the tester
  tries boundary values, then samples with replacement from a local RNG.
  Sampling may repeat inputs or miss combinations.
- Defaults are 100 trials and seed 1. Use 1–100,000 trials and a
  nonnegative signed 32-bit seed. The same contract, seed and budget
  reproduce the input sequence. `:exhaustive?` is true only on successful
  complete coverage of explicit integer intervals, booleans and nil.
- `int?`, `number?`, `string?`, `symbol?` and `keyword?` have small
  example sets. Supply `(t/examples even? [-2 0 2])` for custom predicates
  or structured values. Unsupported generators and invalid examples raise
  errors. Only inputs conforming to the argument Spec are passed to the target.
- Provide `:ret`, `:property` or both. A property receives the input tuple
  and actual result. The first return mismatch, false or nil property, or
  exception stops the check. `:failure` includes `:args` and `:reason`.
  The tester runs code in the current process, with no sandbox or timeout.
  Use pure, terminating functions and immutable examples.

## Function contracts and replay

The AI-authored contract API registers a fixed-arity Bender function by
identity. Registration uses `disasm` for arity checks and therefore requires
assembler access. It never calls the target, precondition or postcondition.
Calling the function still uses its ordinary semantics.

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(defn square [x] (* x x))
(s/fdef square :args (s/cat :x (t/integers -1000 1000))
        :ret int? :effects [:pure]
        :ensures (fn [[x] result] (and (>= result 0) (= result (square (- x))))))
(def report (t/verify square :contract-id :square/v1 :trials 2001))
(assert (and (report :pass?) (= 2001 (report :tested))))
(def args-spec ((s/contract square) :args))
(def cases (t/fixtures args-spec :contract-id :square/v1 :trials 40 :seed 42))
(def saved (t/export-fixtures cases))
(assert ((t/verify square :cases (t/import-fixtures saved) :contract-id :square/v1) :pass?))
```

`s/contract` returns a struct or nil. `:requires` takes the original argument
tuple; false or nil skips that row. `:ensures` takes the tuple and result.
Effects are declarations only. Duplicate declarations raise an error.
Use `s/unregister` to release temporary contracts, especially when a
callback captures its target and keeps the weak registry key alive.

- `t/verify` reports `:bounded` for a successful full traversal of the
  generator's finite domain, `:sampled` for other generated successes,
  `:tested` for successful replay, `:violated` for a failed check and
  `:unknown` for exceptions or zero accepted rows. Inspect `:tested`,
  `:skipped` and `:failure`. These are test results, never semantic proofs.
- Use `:reference` with a trusted second implementation and optionally
  `:compare` with a two-result predicate. The default is `deep=`. Provide
  `:contract-id` to retain an exportable, one-row `:counterexample` on
  failure. Shrinking tries smaller int32 inputs with a default budget of
  100 probes. It preserves the precondition, reason, phase and exception
  value. The report keeps the original failure and any `:shrunk` case.
- Fixture IDs are caller-managed. Change the ID when the contract changes.
  `t/import-fixtures` reads versioned binary data without evaluation;
  replay checks ID, arity and argument validity. Use binary file I/O.
  Supported inputs are nil, booleans, numbers, 64-bit integers, strings,
  keywords, symbols and typed vectors. Import rejects scalar floating-point
  bits the host cannot represent exactly. Supply the oracle again when replaying.
- `t/fixtures` and `t/verify` accept `s/tuple` and fixed `s/cat` arguments.
  Nested cats flatten in argument order. Equal-width `s/alt` branches
  supply whole groups of arguments, so a row cannot combine fields from
  different branches. Every branch needs supported generators, even with
  a single trial. Use `t/check` for explicit examples with structured values.
  The AI-authored fixed-width check for contracts and fixtures limits a
  cat to 64 levels and 4,096 expanded nodes and reference steps. Repeated
  references count each time, even when the branch consumes no arguments.

### Argument permutations

The AI-authored `t/permutations` checks every distinct ordering of a
supplied tuple or array against a fixed argument Spec. This is useful for
finding an order-sensitive bug when the same values occupy different slots.

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(def args-spec (s/tuple int? int? int?))
(def cases (t/permutations args-spec [1 2 1] :contract-id :sum/v1))
(assert (= '([1 2 1] [1 1 2] [2 1 1]) (cases :rows)))
(defn sum3 [a b c] (+ a b c))
(assert ((t/replay sum3 args-spec cases :contract-id :sum/v1 :reference +) :pass?))
```

Supply zero to eight scalar arguments (at most 40,320 orderings).
The generator tries positions in input order and distinguishes values by
their fixture bytes, including positive and negative zero. It keeps only
Spec-valid rows, so the input itself may be in the wrong order. An empty
result yields `:no-accepted-tests` at replay. Preconditions apply at replay.
Set `:shrink-budget 0` to keep a failure within the original permutations.
The fixture seed is always zero. `t/verify` with `:cases` reports `:tested`
on success: the rows cover orderings of these inputs only.

To exercise the same saved fixture in source, native AOT and WPO builds,
use Python 3 and a supported native C toolchain from a clean checkout:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
build/bender -v
BENDER_NO_PROFILE=1 build/bender test/suite-spec-permutations.ben
make NATIVE_EXECUTORS=1 test-spec-permutation-parity
```

The parity test checks all six outputs against a common expected sequence.
Compiled executables can use VM fallback.

### Typed vector fixtures

The AI-authored fixture generator samples `s/tvec` fields of kind `:s32`,
`:f32` or `:f64` at lengths 0, 1, 2 and 4. Supply `t/examples` to exercise
particular values. For example, this checks a mutating function against
the input before the update:

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(defn increment-first [v]
  (put v 0 (+ 1 (in v 0)))
  (in v 0))
(s/fdef increment-first :args (s/tuple (s/tvec :f64)) :ret number?
        :requires (fn [[v]] (pos? (length v)))
        :ensures (fn [[v] result] (= result (+ 1 (in v 0)))))
(def report (t/verify increment-first :contract-id :first/v1))
(assert (and (= :sampled (report :evidence)) (= 3 (report :tested))
             (= 1 (report :skipped))))
```

The target, precondition, postcondition and reference each get fresh
argument vectors. Repeated arguments are independent, even when two
examples use the same object. To test aliasing, construct the aliases
inside the function. For vector results, supply `:compare tvec/equal?`
when comparing elements. Only int32 arguments shrink.

Scalar rows retain the version 1 format. A collection containing vectors
uses version 2. Rows and failure arguments store each vector as a plain
immutable struct with `:fixture/tvec` for the kind and `:bytes` for the
little-endian element bits. Export preserves signed zero and NaN payloads.
Each vector can contain up to 4,096 elements. The limit on vector data
is 16 MiB including five bytes per occurrence, applied separately to
generator examples, the resulting rows and the total vector input across
shrink attempts. Each callback still gets its own copy. Generated successes with a
vector domain are sampled evidence. Replay describes only the saved inputs.

## Guarded loop specialization

`s/tvec` checks the actual kind of a native `:s32`, `:f32` or `:f64` vector.
For example, this contract can help even when the caller supplies the vector
through a dynamic interface:

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(defn bump [v key n]
  (var i 0)
  (while (< i n)
    (put v key (+ (in v key) 1))
    (++ i))
  i)
(s/fdef bump :args (s/tuple (s/tvec :f64) (t/integers 0 3) int?) :ret int?)
```

Build with `BENDER_PATH="$PWD/lib" BENDER_WPO_NOTES=1 build/bender build app.ben --wpo`
from a checkout. Look for `wpo-spec candidate`. The compiler recognizes
literal top-level `s/fdef` calls following a unique `defn` or `defn-`
with explicit `:as` imports of the public modules. The alias names can
vary. It skips functions with existing hints or ambiguous definitions.
It reads literal `s/tvec` and `t/integers` fields of `s/tuple` or flat
`s/cat` argument forms. A literal `:ret (s/tvec :f64)` can also suggest
a layout to a caller through resolved calls and tail wrappers. A known
conflicting return takes precedence. If the result analysis fails to
converge, the compiler retries without result candidates. Import matching
is syntactic. Predicates, test results, effects and return declarations
cannot authorize unchecked operations.

Candidate notes indicate analysis only. Eligible loop strips check live
vector kind, length and exact integer ranges before relying on them.
A mismatch takes checked code or resumes the ordinary executor. The
compiler never silently converts an ordinary array into a typed vector.
`BENDER_WPO_SPEC=0` disables only this source of candidates. The separate
`BENDER_WPO_S32_FLOW=1` experiment propagates integer values from guarded
signed-vector loads. See [measurements and rerun commands](benchmarks.md#spec-and-vector-layouts).

### Reusing named specs during compilation

With `--wpo` or `--production`, the AI-authored experiment
`BENDER_WPO_SPEC_NAMES=1` also reads earlier literal `s/def` declarations
in the same source file. For example, the preceding `bump` declaration
can use these names:

```bender
(s/def :example/data (s/tvec :f64))
(s/def :example/index (t/integers 0 3))
(s/def :example/inputs (s/tuple :example/data :example/index int?))
(s/fdef bump :args :example/inputs :ret int?)
```

Use only one `s/fdef` for the function. Names can also refer to a vector
result. The compiler never consults the runtime registry or executes a
predicate to infer storage. The generated executor checks the values
it actually receives. Setting `BENDER_WPO_SPEC=0` disables both literal
and named candidates. The names experiment defaults to off.

The compiler follows at most 16 earlier declarations per reference.
Within a fixed `s/cat`, nested cats expand in argument order. A tuple
field consumes one argument. For a literal `s/alt` with equal known
widths, the compiler keeps a vector kind or integer range only where
every branch agrees for that argument. It never runs a branch to choose
a prediction. Expansion stops at 32 nested steps including
references, 512 visits or 64 argument slots. Unknown widths prevent
position-dependent predictions beyond the known prefix.
It skips ambiguous registrations, computed names and unproven `s/cat`
field widths. Prefer `s/tuple` for a mix of named fields and predicates.
Independent of inference, native application builds retain the Bender
function for a visible top-level `s/fdef` target and its named
`:requires` and `:ensures` callbacks, including simple aliases and custom
import prefixes. A C wrapper would lose the identity and arity that
registration needs. Macro-generated registrations and computed function
values are outside this check.

To check the collector and linked fallback on Apple Silicon with Apple
Clang and Python 3:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-spec-names
```

To compare two million updates with name resolution off and on, use
fresh output paths. The clean runner checks the VM result and compares
generated C between the instrumented and timed builds before timing:

```sh
python3 -B test/wpo-spec-clean.py --names --measure --out ../named-run
python3 -B bench/wpo_spec_report.py --names ../named-run ../named.csv
```

To isolate the cost of selecting a layout, keep named Specs enabled
in both arms. The AI-authored test checks the same generated C in each
probe and timed pair. It requires one exit from the selected body and
zero entries in the other two for each input. These timings include
process startup. `off` uses the single predicted layout and `on` enables
`BENDER_WPO_VECTOR_VARIANTS`.

```sh
python3 -B test/wpo-spec-clean.py --name-layouts --measure --out ../named-layouts
python3 -B bench/wpo_spec_report.py --name-layouts ../named-layouts ../named-layouts.csv
```

With the pre-experiment revision in the local Git history, run
`make NATIVE_EXECUTORS=1 test-wpo-spec-names ARGS="--gensym-base b7c337200"`
after the clean build to compare the next compiler-generated symbol
after importing each collector.

## Reproduce the checks

Run `make -j4 all`, `build/bender test/suite-spec-reader.ben`,
`build/bender test/suite-spec-tester.ben` and
`make test-aot-clj` from the project root. The reader suite compares
forms against `parse-all`, including the bootstrap and reader sources.
For isolated builds, Docker needs network access for Debian packages and
emulation support when the host and target architectures differ:

```sh
bash test/reader-docker.sh linux-arm64
bash test/reader-docker.sh linux-amd64
bash test/reader-docker.sh windows-amd64
```

The Windows target cross-compiles with MinGW-w64 and runs the executable
under Wine. The Windows CI jobs cover MSVC on Windows hosts.
