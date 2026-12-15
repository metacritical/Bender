# P7 compiler facts diagnostic

The AI-authored P7 diagnostic exposes callgraph's S2 may-sets and validated
profile observations in one read-only snapshot. Enable it from the checkout
root with a built Bender:

```sh
BENDER_FACTS_REPORT=1 ./build/bender tools/callgraph.ben app.ben
BENDER_FACTS_REPORT=1 ./build/bender tools/callgraph.ben app.ben --profile profile.jdn
```

Callgraph appends one `facts-v1 ` line per eligible definition after its
ordinary output and any native emission. The suffix is a Bender data struct
`{:key … :facts {:may … :observed …}}`. The key is a tuple of the exact
disassembly source path, first instruction's source line, definition name,
fixed arity, slot count, codegen flag bits 29–30 (masked, unshifted), and
the complete raw bytecode-word tuple. The report requires a unique name in
the registry, a matching registry source, a positive source line, and
fixed positional arity. It skips alternate registry entries marked as
duplicates and definitions without bytecode.

- **`:may`** contains `:params` (one entry per parameter slot) and `:return`
  from the S2 fixed point. Each entry is a sorted tuple of class keywords
  or `:top` for unknown. The lane is absent for tainted definitions or an
  incomplete S2 run. These summaries are flow-insensitive and reflect the
  code and calling contexts S2 models. This lane never reads profile types,
  though `--profile` can cause callgraph to retain additional definitions
  for analysis.
- **`:observed`** is a tuple of separate profile rows containing `:calls`,
  `:signatures`, `:from`, and `:type-from`. Callgraph's existing validator
  and source/line/name filter run first; a mismatched identity rejects the
  entire name bucket. This diagnostic also drops individual rows with
  zero calls, a stale codegen generation, or any closed signature of the
  wrong arity. `:open` and missing histograms are preserved as such; neither
  supplies a concrete argument vector. The diagnostic does not combine
  counts or provenance across rows.

`tools/sa-facts.ben` exports `lookup` for comparing a parsed snapshot with
a compiler or live `disasm` result. It returns the two lanes only when the
key matches exactly. Different path spellings or different bytecode from
the loader and the analysis thunk can cause a miss. The key does not bind
constants, captures, closure identity, or mutable state. Profile rows
carry source/line/name and codegen generation, so an older same-generation
row with the same identity and arity can still match. A lookup match does
not prove a live guard, a legal native ABI, or the equivalence of two
functions.

The stdout format is a diagnostic, separate from the proposed persistent
sidecar in [the static analysis design](static-analysis-design.md#62-facts-sidecar-writerreadertrust).
There is no AOT or JIT consumer, installation or admission decision,
or deoptimization contract in this slice.

The regression is discovered by `make test`. Run it alone with an
existing binary from the checkout root:

```sh
BENDER_NO_PROFILE=1 ./build/bender test/suite-sa-facts.ben
```
