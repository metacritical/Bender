# Desktop JIT and Bender microbenchmarks

This AI-authored port follows the user's direction to publish the desktop
JIT and its benchmark evidence separately from other development. It starts
at `a55ec4f55` and ports selected changes from `ac3ab662e..890c88608`, not
that history. Principal sources: scalar strips and count-poll replay
(`4cf33e169`, `8d165632a`, `a7dc56425`), empty-timer fast path (`ce3cfd6ca`),
opcode re-entry validation (`81123a4f5`), opt-in root-turn reuse (`2447439f1`),
short hex reader (`893efaf20`), shared emitter (`4c9b64136`), and the desktop
JIT and replay gates (`46a0b7b78` through `890c88608`). The scalar planner
keeps the original-word and control-flow proofs without porting typed-vector
residency, nursery GC, or native-v2 changes.

- [Desktop JIT command and limits](../../tools/desktop-jit/README.md)
- [One-million-fiber trampoline wave and same-host JIT-era rerun](trampoline-wave-screen/README.md)
- [Focused emitted-C and replay checks](desktop-jit/README.md)
- [Eight-workload untimed parity check](jit-offline/README.md)
- [AOT](aot/README.md), [VM PGO](vm-pgo/README.md), and
  [pi-sum scheduler experiments](pi-sum/README.md)
- [Matrix statistics and BLAS preparation](matrix-index/suite-results.md)

[`upstream/`](upstream/README.md) is a snapshot of
[JuliaLang/Microbenchmarks](https://github.com/JuliaLang/Microbenchmarks)
with its [MIT license](upstream/LICENSE.md) and the AI-authored Bender and
SBCL ports. The upstream benchmark sources retain their original attribution.
This tree is separate from the Benchmarks Game.

Timing receipts are historical, not new performance measurements on the
publication base. Some reproduction scripts reference old revisions,
scratch-built runtimes, or external dependencies. Those are experiment
inputs, not bundled tools. The focused desktop, reduction replay, and
eight-workload untimed checks build and run on the publication tree.
