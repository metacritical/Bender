# Matched weighted-reduction instructions: Bender versus SBCL

**AI-authored source, measurement and report; user-directed.** Measured on the
same ARM64 host using SBCL2.6.10 and the frozen Bender resident executor from
the committed numeric-loop experiment. This replaces no old spectralnorm
estimate and does not repeat or reverse the frozen S5 experiment.

## Frozen-artifact deployment qualification

A later source-generation census discovered that the resident Bender binary
measured here uses an explicit assembled descriptor lacking HASENVS metadata;
normal source compilation on this host sets that bit even with zero captured
environments, causing the resident-pattern matcher to refuse the same source
shape. The counts below remain valid for the frozen explicit-descriptor
microbenchmark, **not as normal default/opt-in source-AOT coverage evidence**.
See the deployment correction in numeric-loop-residency-results.md. The new
multi-workload study uses actual source-function descriptors and separately
counts ordinary generation coverage; no measurement here was rerun.

## Direct answer

For the SAME double-precision weighted recurrence, **SBCL emits6 continuing-loop
instructions; Bender emits8caller-side instructions plus its poll helper**.
Both generate one `FMUL` and one accumulator `FADD` with numeric values in
hardware registers. The remaining major difference is per-backedge runtime
polling in Bender, not per-arithmetic boxing or type checking.

Measured whole-process retired instructions, normalized by100Miterations:

| Metric | Bender resident | SBCL native |
|---|---:|---:|
| Continuing caller loop instructions | **8 + poll execution** | **6** |
| Arithmetic multiply + accumulator add | 2 | 2 |
| Median process retired instructions | 3,023,848,315 | 701,604,407.5 |
| Process instructions /100Miterations | **≈30.24/iteration** | **≈7.02/iteration** |
| Median inner execution interval | 213.172ms | 102.386ms |

Paired geomeans: Bender/SBCL **4.3103× process instructions** and **2.0288×
inner elapsed**. Do not derive4.31 from8/6: Bender's8 excludes the entire poll
callee/TLS lookup, while process counters include executed callees and startup.
This is not a claim that SBCL is globally twice as fast or that Bender's
interpreter matches native SBCL.

## Code and semantic controls

Bender:

```bender
(defn weighted-reduction [n scale]
  (var total 0)
  (var i 0)
  (while (< i n)
    (+= total (* i scale))
    (++ i))
  total)
```

SBCL kernel (`study/bench-weighted-sbcl.lisp`):

```lisp
(declaim (notinline weighted-kernel))
(defun weighted-kernel (n scale)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale))
  (let ((total 0.0d0) (i 0.0d0))
    (declare (type double-float total i))
    (loop while (< i n)
          do (let ((product (* i scale)))
               (declare (type double-float product))
               (setf total (+ total product)))
             (setf i (+ i 1.0d0)))
    total))
```

n AND induction variable i are doubles in both; no SBCL integer-counter
advantage. Separate multiply/add order is retained; no FMA, unrolling or
closed-form replacement appears in either actual loop. SBCL inputs are parsed
from runtime environment variables before the timer and cross a NOTINLINE
function boundary; its measured child loads a precompiled definitions-only
FASL rather than compiling during the experiment. The SBCL external entry
checks arity/double tags and unboxes before the loop; it boxes its double
return after the loop. Safety3 is preserved, not tuned down to safety0.

SBCL dynamically masks invalid/overflow/divide-by-zero FP traps outside the
inner timing interval to match Bender's nontrapping execution for those
conditions. The measured inputs are finite binary-exact quarters, so no
universal NaN/exception equivalence is asserted. SBCL uses `FCMPE`, Bender
`FCMP`; signaling-NaN semantics are outside this finite comparison.

## Actual machine code

SBCL, steady continuing path from disassembled loaded FASL:

```asm
FMUL  D2, D0, D4       ; product = i * scale
FADD  D1, D1, D2       ; total += product
FMOV  D2, #1.0d0
FADD  D0, D0, D2       ; i += 1
FCMPE D0, D3          ; i < n
BMI   loop
```

All6 instructions execute per continued iteration. `FMOV #1` is present,
so calling this a5-instruction loop would be wrong. No loop-body loads,
stores, calls, type checks, allocations or explicit backedge polls occur.
Normal SBCL pending-interrupt checking is visible after return-box allocation,
not at each backedge in this compiled function. This behavior was not disabled
or altered by the experiment.

Bender, from the actual measured executable:

```asm
fmul d12, d9, d11
fadd d10, d10, d12
fadd d11, d11, d13     ; 1.0 already resident
mov  w0, #1
bl   _bender_native_poll
cbnz w0, interrupt_exit
fcmp d11, d8
b.mi loop
```

No load/store occurs on this8-instruction caller path. The poll's usual
quantum0/auto_suspend-clear path adds14instructions in the Bender helper
itself, INCLUDING an indirect call to the macOS TLS resolver but EXCLUDING
instructions executed inside that resolver. The helper reads runtime flags
and saves/restores its call frame. Thus8+14=22is still **not the full dynamic
iteration count**; TLS execution adds more. This aligns with, but is not a
substitute for, the measured≈30inclusive instructions/iteration.

Bender's executor prologue saves preserved registers once and restores them on
exit; VM-slot materialization occurs on loop completion or interruption. Its
per-edge check preserves exact VM scheduling/resumption, a stronger/different
polling contract than the observed SBCL loop. The comparison reports that cost
rather than disabling it to make the loops artificially alike.

## Fixed execution and results

Both: n1,000,000, scale0.25,100function calls,100Miterations. Each result is
124,999,875,000; checksum12,499,987,500,000, bits`42a6bcc2a117c000`.
Both checksum and disassembly were checked; checksum alone cannot prove the
compiler did not fuse or transform exact arithmetic.

One excluded warmup per language, then16paired trials alternating Bender/SBCL
and SBCL/Bender. No retries, dropped trials, tuning or extra samples.
All32kept+2warmup children exit0 with exact n/repetition/checksum agreement.
SBCLpair14=161.078ms was retained (other SBCLtrials≈100–108ms), not rejected.

| Metric | SBCL/Bender geometric ratio | Fixed paired-bootstrap95% |
|---|---:|---:|
| Inner elapsed | 0.492909 | [0.476456,0.523913] |
| Whole-process instructions | 0.232005 | [0.231720,0.232294] |
| Whole-process cycles | 0.569052 | [0.564867,0.573965] |

Independent read-only audit verified all34rawstatuses/stdouts, pairedorder,
raw resource counters, frozen hashes and source/disassembly; independently
recomputed all medians/geomeans/seed20261118 bootstrap intervals exactly.
No additional benchmark execution was performed by reviewers.

## Measurement boundaries and caveats

- Whole-process counters include different runtime startup, SBCLcore/FASL load,
  argument parsing, printing, teardown and wrappers. SBCL's command additionally
  invokes `/usr/bin/env` and the Homebrew launcher. These totals divided by100M
  are inclusive normalization, NOT precise hot-loop counts or equal startup.
- Inner intervals exclude parsing/initial allocation, but Bender includes99
  fiber resets/100resumes/result checks while SBCL makes100native calls and
  boxes100returns. This is actual native-through-runtime use, not identical ABI.
- Bender's C clock is `CLOCK_MONOTONIC`; SBCL uses `get-internal-real-time`
  with1,000,000units/sec. Its elapsed_ns field is a conversion with microsecond
  precision, not a nanosecond-resolution clock.
- Bender quantum0 still polls each backedge. SBCL's compiled loop does not.
  Scheduler/GC interruption guarantees are therefore NOT equivalent.
- These are fixed executable/core results on one host; bootstrap intervals
  reflect sampled-pair variation, not cross-machine/compiler generality or
  removal of all cross-runtime confounds. No baseline subtraction or claimed
  startup-free retired count was used.
- The Bender executable SHA`38782575...036a6` was built before integration and
  matches the already-committed numeric-loop experiment. Current master is
  `7645d666`; this is explicitly a frozen-artifact comparison, not a newly
  rebuilt master binary or rerun of frozen S5.

## Reproduction and durable evidence

Protocol: [bender-sbcl-weighted-protocol.md](bender-sbcl-weighted-protocol.md).
Driver source: `study/bench-weighted-sbcl.lisp`; fixed runner:
`study/bench-weighted-compare.py`. Compile SBCL source once outside trials:

```sh
/opt/homebrew/bin/sbcl --noinform --no-sysinit --no-userinit --non-interactive \
  --eval '(compile-file "study/bench-weighted-sbcl.lisp" :output-file "<private>/weighted.fasl")'
# Freeze source/FASL/runtime/core/command hashes in a manifest, inspect code,
# then run the fixed protocol (output path must be new):
python3 study/bench-weighted-compare.py <manifest.json> <private>/fixed-pairs
```

Raw root `/tmp/bender-sbcl-weighted-UXOcc9b6`; compile/disassembly root
`/tmp/weighted-sbcl-evidence-PKvUKd30`. Exact commands, source/FASL/core/runtime
hashes, raw paired JSON/CSV, summary, and both disassemblies are preserved in
[bender-sbcl-weighted-evidence](bender-sbcl-weighted-evidence/).
SBCLruntimeSHA`2940324a8da2acad1d76210e1832e2c27729aca4144761fe2a5ca28664bc7236`;
coreSHA`3097d1ff7e767fedabd6aaa0e76665887d5bbf7cc3bfdd8e0af24f0b734b0001`.
No runtime source change, performance tuning, commit or push was performed for
this comparison.
