# Which Julia microbenchmarks reached the live Clang backend?

This AI-authored **trusted-suite diagnostic** runs the eight unmodified
workload definitions, at official sizes. It finishes a whole interpreted
suite, then submits the two definitions accepted by the historical offline
adapter to the desktop owner's actual `prepare` routine. It uses the same VM,
original functions, exact body checks, compiler controller and native attach
path. It does not add a general file loader to the restricted `bender-jit` CLI.

- `mandel` installed and ran (3,710 entries, 1,627,596 recorded operations in
  a measured suite). Its row took **0.487 ms in the VM, 0.274 ms with live
  compilation, and 0.184 ms with the same executor prelinked**. Linking mode
  is not a guarantee of identical speed.
- `pisum` was refused: it captures the mutable array that receives each sum.
  The live owner requires a closed definition. The other six rows had no
  submitted native target. Their times are useful controls, not JIT speedups.
- All eight answers and the complete print-file hash matched in VM, live and
  linked modes. Each live process compiled its own identical C unit; the linked
  comparison used the same runtime object. [Six balanced blocks](receipt.json).

A [separate matched experiment](../matched-prelinked.json) used the production
desktop command and a **bounded, closed** 100,000-term reduction. One cold
call ran in the interpreter; all 1,023 subsequent live calls returned natively.
Warm time was 0.186 ms live versus 0.162 ms prelinked (paired ratio 1.138).
Process time was 567 vs 173 ms respectively. This is not the full pi-sum row.

```sh
make NATIVE_EXECUTORS=1 desktop-jit
python3 -IB bench/micro/desktop-jit/suite-live/run.py build/jit-eight
python3 -IB bench/micro/desktop-jit/matched-prelinked.py build/jit-matched
```

The [automatic image tier](../../../../docs/internals/auto-jit.md) is separate
from this Clang backend and does not incur its process or dylib load costs.
