# randmatstat cumulative ablation

AI-authored, same-host estimate of where the vendored `randmatstat` spends
time. The driver keeps the original fill, `gram!`, `matmul!` and `trace4`
definitions, then times a full representative iteration and each phase in
isolation. The shares are estimates from those separate clocks. The
[paired A/B](../array-affine/README.md#results) measures the effect of the
compiler change on the unchanged whole benchmark.

| Step | Share of one iteration | ns |
|---|---:|---:|
| Four `fill-randn!` plus P/Q placement | 3.8% | 16,230 |
| `gram!` (20×20 and 10×10) | 12.4% | 52,380 |
| `matmul!`/`trace4` (20×20 and 10×10) | **84.5%** | 356,610 |
| Whole iteration | 100% | 421,780 |

Two independent checks agree: the parts sum to the measured iteration within
20%, and `randmatstat 1000` divided by 1000 gives 437 µs per iteration
against 422 µs measured directly. The earlier ad-hoc probe did not
reconcile and is superseded by this receipt.

The result made the affine-indexed multiply loop the first target: the fills
and `gram!` together account for under a fifth of the modeled iteration.

```sh
python3 -IB bench/micro/aot-parity/randmatstat-ablation/run.py build/rmstat-ablation
python3 -IB bench/micro/aot-parity/randmatstat-ablation/run.py build/rmstat-affine --affine
```

The first command disables the affine strip to reproduce the original control.
The second runs the same measurements with the strip enabled.

The rerun moved the isolated `matmul!`/`trace4` phase from 375.86 to 260.11 µs
and the unchanged 1,000-iteration call from 440.76 to 334.96 ms.
The [original receipt](receipt.json) and the rerun receipts
([off](affine-off.json), [on](affine-on.json)) record source hashes,
machine settings and every phase.
