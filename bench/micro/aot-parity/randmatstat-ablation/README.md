# randmatstat cumulative ablation

AI-authored, same-host attribution of the unchanged vendored `randmatstat`
before any new lowering. The driver keeps the original fill, `gram!`,
`matmul!` and `trace4` definitions and times one iteration body in the same
function shape as the benchmark, then omits one step at a time. It does not
substitute a rewritten implementation, so the shares describe the real code
path.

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

The conclusion is that an affine-indexed matmul inner loop is the only
worthwhile next target. The fills and `gram!` together are under a fifth of
the iteration.

```sh
python3 -IB bench/micro/aot-parity/randmatstat-ablation/run.py build/rmstat-ablation
```

The [receipt](receipt.json) records the vendored-source hash, machine,
settings, every arm, and the reconciliation checks.
