# AI-authored poll call versus visible poll measurement

Archive HEAD `40f53ecd1`, Apple M2 Pro, scratch `/private/tmp/poll-call-cost.IVgrJxf5`. Under user direction this compares current implementations, not the originally proposed hypothetical call: A is default native generation, B enables `BENDER_NATIVE_PC0_ENTRY=1 BENDER_NATIVE_POLL_VISIBLE=1` during generation. Same native-enabled runtime (`make -j4 NATIVE_EXECUTORS=1`), native AOT `--no-auto-pgo`; execution uses `BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1`. No code change was needed; scratch patch embedded below.

## Results

| Program | A median s | B median s | median paired B/A | paired bootstrap 95% CI | initial / selected flagged | approximate native polls |
|---|---:|---:|---:|---:|---:|---:|
| mandelbrot 1600 | 1.189 | 1.071 | 0.929 | [0.811, 1.220] | 5/5 / 5/5 | ~61,277,600 |
| spectralnorm 5500 | — | — | not measured; native source identical | — | — | ~3,648,490,000 |
| nbody 5000000 | — | — | not measured; native source identical | — | — | ~1,110,553,000 |
| fannkuch 10 | — | — | not measured; native source identical | — | — | ~347,105,000 |

Mandelbrot median paired wall-time saving divided by estimated native polls: **1.22 ns per estimated native poll**. This is not an isolated per-call cost: PC0 entry dispatch also changes, the denominator includes native polls outside mandel-iter and is not directly counted, and the CI includes substantial slowdown. All five selected retries are contaminated. Absolute times and ratio are load-caveated; do not use these results as precise design guidance.

For the other three cases, default and opt-in generated `native.c` are byte-identical; this establishes no generated-executor difference, not literal whole-program timing equality (images were independently generated). Default disassembly has `bl _bender_native_poll` in spectralnorm nx_2/Au and nx_3/Atu; nbody nx_3/advance; fannkuch nx_1/count-flips and nx_2/fannkuch-core. Thus these executors already incur out-of-line calls today. A redesign call may still have different ABI, implementation or optimization cost: no evidence proves exact cost neutrality.

Mandelbrot alone emits poll views in nx_1_pc0 and nx_1_resume, entry/resume clones of mandel-iter. Disassembly confirms view lookup and inline decrement (e.g. 0x100001eac `sub w9, w9, #0x1`); fallback calls remain. PC0 eligibility (`tools/native-pc0-entry.ben:14–28`) rejects specialized loops, bytecode >128, slots >32, non-allowlisted operations including collection access or calls, and no backward jump. The other programs use collections/calls; exact rejection reason for each generated function was not instrumented.

Historical approximate counts are native expiry counts from `docs/internals/quantum-expiry-counts.md` multiplied by 200, not direct measured polls; partial quanta and configuration/path differences are omitted. Interpreter expiries are separate (spectralnorm 0; nbody 527,639; fannkuch 68,146; mandelbrot 27,166).

## Protocol and contamination

Mandelbrot had one warm-up per arm and five alternating-order pairs, each initial pair retried once if either run sampled an external process above 15% CPU. All initial and retry pairs were flagged. Samples used macOS `ps` approximately 1 Hz; its %CPU is a decaying estimate, not an instantaneous meter. The harness excluded itself and children, the benchmark, processes matching Anton/Blueant/c0ntext paths and WindowServer; unidentifiable WebKit renderers were conservatively retained. Sampling can miss bursts. The retry is selected regardless of whether it is also flagged. 20,000 bootstrap resamples of the five paired ratios, seed 20261130, percentile 2.5/97.5; such a small sample and interference make the interval highly fragile. Raw pair timings, process names and maximum sampled CPU, load averages, and hashes: `exp/mandel-raw.json`. All measured outputs and warm-ups matched independent expected/perf oracle and exited zero.

Both arms of all other programs were output-checked at perf size, outside timing campaign. Generated source SHA-256:
- spectralnorm: `3ddca168b1c6976c4abbdb1852eff5ef7e00858553cfd274512d84437b84a95c` (both arms)
- nbody: `6727e88578359b31100fd7346002eaf582cd4feae20ebef9322be2cbc2240057` (both arms)
- fannkuch: `06c312f396025a44e877fabb2e86d1c99f726a0a878cf24c74d3452f0749b552` (both arms)

## Scratch patch, verbatim

```diff
```

AI-authored scripts: `exp/measure-mandel.py` and `exp/final_report.py`; machine-readable summary: `docs/internals/poll-call-cost-measurement.json`. Disassembly: `default/*.asm`, `exp/mandelbrot.asm`. No repository files were intentionally changed.
