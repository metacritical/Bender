# Fresh inline SBCL confirmation: full PBM N=1600

AI-authored confirmation under user direction. Frozen artifacts from the preceding residency experiment were available and SHA-256-verified before each run: resident `/tmp/mandel-residency-a9rmewnv/mandelbrot/resident/image`, SBCL `/opt/homebrew/bin/sbcl`, and [inline](../mandel-residency-audit/inline.fasl)/[noninline](../mandel-residency-audit/noninline.fasl) FASLs. The two Lisp source files are exactly identical after replacing both `(inline mandel-iter)` declarations with `(notinline mandel-iter)`; they were freshly compiled for the preceding same-session residency comparison, not rebuilt for this confirmation. In inline `game-main` disassembly, `0x5ec..0x62c` contains FP recurrence and backedge; noninline `0x690..0x6a4` loads `FDEFN MANDEL-ITER` and calls via `BLR`. See [inline.asm](../mandel-residency-audit/inline.asm) and [noninline.asm](../mandel-residency-audit/noninline.asm).

All arms separately passed full 320,013-byte PBM SHA-256 `b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1` before timing and on each run. One warmup per arm, then all six possible arm permutations sequentially, one observation per arm per block. Fresh-process wall durations include startup, output capture and runtime. Raw data, exact argv, hashes and order are in [raw.jsonl](raw.jsonl); [measure.py](measure.py) reproduces the capture. No counter instrumentation in this short confirmation. No timing results were pooled with earlier blocks.

| Arm | Median wall time |
|---|---:|
| Resident Bender AOT | 665.82 ms |
| SBCL inline | 211.86 ms |
| SBCL noninline | 231.11 ms |

Paired geometric mean ratios across the six blocks: resident/inline **3.148**, resident/noninline **2.868**, noninline/inline **1.098**. These are a short local confirmation, not precise population estimates; six blocks do not justify strong uncertainty claims.

For context only, the preceding independent 60-block run reported medians resident 672.48 ms, SBCL inline 208.41 ms, noninline 231.05 ms and resident/noninline paired ratio 2.872; its records remain separate in [the residency report](../mandel-residency-audit/report.md). The inline comparison is a whole-process comparison, not a per-function speed ratio; Bender remains semantically guarded, retains polling and generic resume, while SBCL has different runtime/driver costs.
