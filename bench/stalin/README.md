# Stalin Scheme benchmark adapter

This AI-authored adapter uses the original workload files from the local
[Stalin](https://github.com/barak/stalin) 0.11 checkout inspected at
`3512824660`. It enrolls **47 distinct cases** from the original old (38) and
FDLCC (20) runners, with their 11 shared cases each scheduled once. The BCL
runner reuses FDLCC cases with different compiler strategies and is not a
third set of workloads. The original Scheme files and data stay in the
external checkout, along with their attribution and licensing.

```sh
make bench ARGS="--list --suites stalin"
make bench ARGS="--suites stalin --stalin-source /path/to/stalin --out build/stalin-panel"
```

The source path defaults to `~/Development/Projects/stalin` and can also be
set via `STALIN_SOURCE`. Set `STALIN_BIN` to a runnable compiler and
`CHEZ_BIN` to the Chez executable if they aren't on `PATH` (`chez`, then
`chezscheme` for Chez). The adapter
stages each compiler's source branches in the output directory. It uses
separate scratch directories for each launch, copies stock input fixtures
for `fread`, DFA, `dynamic`, and `nfm`, and never modifies the upstream
checkout. It does not build the legacy Stalin compiler itself.

The Stalin and Chez arms use the original sources. Other ports are tracked
under [`ports/`](ports/) and are distinct from those Scheme executions. In
particular, `stalin/fannkuch` uses the original max-flips-only algorithm and
ten invocations at `n=10`; it does not reuse the Game `fannkuch` score.

Known stdout cases are checked against fixed expected output. The remaining
cases use an unscored Chez reference when available. The adapter compares
observable output, including the file written by `fprint`. Benchmarks whose
original programs complete silently are recorded as **exit only** unless
they have a checked output; their launches do not get a ranked timing.
Source and input digests, build results, and trial receipts are retained.

## Targeted native comparisons

| Case | Native ports added | Why this is useful |
|---|---|---|
| `takr` | Bender, C, SBCL | Extends `tak` from self-recursion to the original 100 mutually recursive call targets. The adapter generates native sources from Richard Gabriel's public-domain call graph and refuses a changed program shape. |
| `integ` | Julia and SBCL, alongside Bender | Tests higher-order calls in a numeric kernel with the same nested integration and exact `0.0` result. |
| `gold`, `gold2` | Bender | Compares the original continuation returns with the linked-list return variant of the same floating-point search. Each accepts one finite numeric result within `1e-10` relative error of the original Chez run. |

There is no timing qualification for these new ports yet.
