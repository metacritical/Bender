# S3 polyvariant copy census

The AI-authored `tools/sa-copy-census.ben` is an opt-in diagnostic for
[S3](../recovery/analysis.md#s3). It reads a single build's callgraph stdout and
reports which definition/arity/argument-class combinations might justify a
specialized copy under a bytecode budget.

From the checkout root, using an existing matching Bender binary and an
existing profile for `app.ben`:

```sh
export BENDER_TOOLS="$PWD/tools" NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1
BENDER_FACTS_REPORT=1 timeout 30s ./build/bender --no-jit tools/callgraph.ben \
  app.ben --profile profile.jdn > facts.txt </dev/null
timeout 30s ./build/bender --no-jit tools/sa-copy-census.ben facts.txt </dev/null
```

The census prints one Bender data struct (`bender-sa-copy-census-v1`). Optional
arguments after `facts.txt` are `[TOTAL-WORDS [PER-DEF-WORDS]]`; the defaults are
4,096 and 256. Either limit can be zero to leave every request generic.
The standalone tool reads the existing [P7 `facts-v1` lines](sa-facts.md) as
data, ignoring other stdout. An empty capture yields `:no-snapshots`. A
malformed facts line fails the command with its input line number. P7 writes
structural tuples with parentheses; bracket tuples compare differently in
Bender and are rejected. Observed signatures accept VM profile tags only
(for example, `:abstract` for an abstract value); S2 classes remain separate.
This is a local diagnostic stream, separate from the persistent sidecar
proposed in the [static analysis design](static-analysis-design.md#62-facts-sidecar-writerreadertrust).

## Evidence and budget

- The exact P7 definition key and the full ordered class vector identify a
  request; the key already includes fixed arity. Repeated vectors, including
  recursive entries, use the same request. The census does not traverse
  recursive edges or expand a Cartesian product of slot classes.
- A request needs a single closed histogram in which the vector has at least
  16 calls and at least 75% of calls, with at least one call to a genuinely
  different vector. Rows are never pooled: `:observed-max-count` is the
  largest single-row count, and `:support` describes the strongest *qualifying*
  row, chosen by greatest count and then smallest row total. A cold vector,
  an insufficient majority, and a monomorphic histogram receive distinct
  refusal reasons. Open or missing histograms and absent observations have
  definition-level reasons.
- `:may` carries the separate S2 summary when present. It neither creates
  requests nor filters profile vectors. Conflicting S2 summaries for one P7
  key suppress that summary and refuse its proposals.
- Requests are considered in descending order of qualifying count. Ties use
  the serialized definition key and then the serialized argument vector,
  ascending. Each potential copy costs the original bytecode word count;
  this estimates the body alone. At most two copies per definition fit, also
  subject to the cumulative per-definition and total word limits. A refusal
  leaves both budgets untouched. `:potential-copy` records a qualifying
  request within budget. Each definition retains the generic boxed version
  outside these budgets, including for unobserved inputs.

P7 has no caller PC or S1 context in this stream, so this is a definition-level
census even when using an I1 workload. It covers the fixed-arity definitions
P7 can identify; definitions omitted by P7 are outside the census. P7 filters
stale codegen rows before publication, but a same-generation stale row can
still look current. The key does not bind constants or captures.
`:live-authority :none` applies to the entire report. There are no generated
copies, entry guards, or P4 exits to validate in this slice.

## Small I1 witness

The spectral-norm I1 port at `N=4` observes `Au` with `(:number :tuple)` 20
times. With the extra boxed array call below, the census proposes one 6-word
copy for the tuple vector and records `:below-hot-count` for the array vector
(one call). Omitting the extra call gives `:no-observed-alternative` for the
tuple vector. The temporary source replaces the port's explicit `os/exit`
with a normally returning `main` so the interpreter writes its profile.

```sh
export BENDER_TOOLS="$PWD/tools" NATIVE_EXECUTORS=1
dir=$(mktemp -d)
app="$dir/spectral-norm-idiomatic.ben"
sed -e '$d' -e 's/^(defn main /(defn run-spectral /' \
  bench/micro/extended/spectral-norm/bender/spectral-norm-idiomatic.ben > "$app"
cat >> "$app" <<'BEN'
(defn main [& args]
  (run-spectral ;args)
  (Au 4 @[1.0 1.0 1.0 1.0])
  nil)
BEN
env -u BENDER_NO_PROFILE BENDER_PROFILE=1 BENDER_PROFILE_OUT="$dir/profile.jdn" \
  timeout 30s ./build/bender --no-jit "$app" 4 </dev/null
BENDER_NO_PROFILE=1 BENDER_FACTS_REPORT=1 timeout 30s ./build/bender --no-jit \
  tools/callgraph.ben "$app" --profile "$dir/profile.jdn" > "$dir/facts.txt" </dev/null
BENDER_NO_PROFILE=1 timeout 30s ./build/bender --no-jit \
  tools/sa-copy-census.ben "$dir/facts.txt" </dev/null
```

## Regression

`make test` discovers the ordinary suite. To run it alone:

```sh
BENDER_TOOLS="$PWD/tools" NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 \
  timeout 30s ./build/bender --no-jit test/suite-sa-copy-census.ben </dev/null
```
