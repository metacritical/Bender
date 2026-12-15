# S3 candidate coverage on I1

This AI-authored check runs the eleven idiomatic Bender ports at the extended
manifest's `check` sizes. It needs Python 3, Make and a native-executor build.
Run from the checkout root with a fresh output path:

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 check-sa-copy-census ARGS='--out build/i1-census' </dev/null
```

To reuse a matching compiler in another checkout, pass
`S3_BENDER=/absolute/path/to/build/bender`. The runner uses the tools and
manifest in the current checkout. It saves the compiler hash, command lines,
stdout, stderr, profiles, [P7 facts](sa-facts.md), [S3 reports](sa-copy-census.md)
and `summary.out` in the selected directory. No wall times are measured.

Each VM runs with `--no-jit` and explicit profile output. Its answer must pass
the I1 manifest comparator before callgraph reads the profile. Each port gets
its own budget. P7 deliberately omits both `count-flips` arities; the runner
permits that specific diagnostic. An empty or entirely unobserved port, or
one without a closed vector for an observed definition, needs investigation.
The runner fails rather than classifying missing evidence as monomorphic.

## AI-run check

At `30f937c30` with the matching `820cc570e` compiler all eleven outputs
passed. Of 70 eligible definitions, 67 had one observed argument vector,
two were unobserved, and one had multiple vectors. JSON `serialize` received
308 numbers, 188 tuples, 44 strings and 44 structs. Its largest group was
52.74% of 584 calls. The 75% rule and real-alternative requirement yielded
zero proposed copies and zero charged words. These are observations of the
check inputs, not proof about other calls or justification to drop fallback.
