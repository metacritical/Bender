# Native boundary exit attribution

**AI-authored diagnostic report and scratch instrumentation, under user direction.** No repository source was modified; no timing or optimization claim is made.

## Method and limits

Source HEAD `093893f11d06a3df2e2179972ea973612cc3b5ba`; archived scratch root `/private/tmp/boundary-attribution.dq3qeU`. Built with `make -j4 NATIVE_EXECUTORS=1`, then `python3 checkout/bench/benchmarksgame/compare-tuples.py build <root> --arms native --programs nbody,fannkuch,mandelbrot,fasta,spectralnorm,k-nucleotide,revcomp`. These use `--native --no-auto-pgo`, default feature switches (division off), `/usr/bin/clang`, and the scratch tools. Each image ran once with `BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 LC_ALL=C` and `--work-profile <file>`, at perf sizes nbody 5000000, fannkuch 10, mandelbrot 1600, fasta 700000, spectralnorm 5500; the other two read fasta 400000 input. The generated input matched its independent perf SHA-256. All seven exited zero and their stdout matched the independent `expected/perf` oracle. Counts are from those very same runs; neither repetition nor controlled negative fixtures were performed.

The nonallocating scratch counters are process-global and non-atomic, intended only for these single-thread benchmarks; 8,192 bounded rows and name truncation are limitations (all runs report overflow=0). Rows group by definition name rather than unique identity; same-name definitions can merge. Opcode values are mapped from the source `BenderOpCode` enum. `boundary` marks NX_BOUNDARY; `other` covers fallback and interrupt stops. Per-site counts include interrupts; interrupts are separately classified and do not increment work-profile `vm_exits`. A stop's reason is the first refusal, or the post-pop gate; non-return means the helper refused the unexecuted opcode, including tail calls and ordinary fallback, not necessarily a failed return. Entrance/tail/root is the helper's combined frame gate; the code has no independent vararg/environment refusal here. Observer combines breakpoint and profile. Pending quantum is counted as interrupt, not a refusal. No signal or epoch condition is inferred beyond actual branches. Deferred pop success is recorded before the collection seam; a nonlocal unwind there would leave an unclassified success, not a fabricated refusal. The complete row partition and pop partition held for these runs. No overflow checks on 64-bit counter arithmetic; measured totals are far below overflow.

Reconciliation is exact here: generated boundaries equal the sum of boundary rows; actual VM exits equal the sum of all refusal reasons excluding interrupt. Boundary rows that continue natively are not VM exits; non-boundary fallback rows can be VM exits; interrupts are neither. The aggregate difference alone cannot identify a cause. Work-profile’s `continuation_refusals` concerns call-entry and is not this return-refusal census.

## nbody

Default division-off: `advance` PC 26 DIVIDE dominates boundary exits. Its PC 88 returns all pop and continue in native caller; they are not VM round trips. Five million call-site fallbacks add VM exits. This does not measure the earlier division-on experiment.

Generated boundary sites **54,723,649** = work-profile **54,723,649**; actual refusal/VM exits **54,748,786** = work-profile **54,748,786**. Deferred pops **4,974,883**, continued natively **4,974,876**, interrupts **5,552,765**.

VM-exit reasons: disabled 0; observer 0; nonreturn 54,748,779; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 7; mask 0; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `advance` | 9 | `CALL_1` (84) | other | 251,255 | 0 | 0 | — | 251,255 |
| `advance` | 10 | `CALL_1` (84) | other | 251,258 | 0 | 0 | — | 251,258 |
| `advance` | 12 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 13 | `CALL_1` (84) | other | 251,257 | 0 | 0 | — | 251,257 |
| `advance` | 15 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 16 | `CALL_1` (84) | other | 251,255 | 0 | 0 | — | 251,255 |
| `advance` | 24 | `CALL_1` (84) | other | 251,257 | 0 | 0 | — | 251,257 |
| `advance` | 26 | `DIVIDE` (12) | boundary | 49,748,743 | 0 | 0 | nonreturn 49,748,743 | 0 |
| `advance` | 33 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 34 | `CALL_1` (84) | other | 251,255 | 0 | 0 | — | 251,255 |
| `advance` | 39 | `CALL_1` (84) | other | 251,255 | 0 | 0 | — | 251,255 |
| `advance` | 40 | `CALL_1` (84) | other | 251,258 | 0 | 0 | — | 251,258 |
| `advance` | 45 | `CALL_1` (84) | other | 251,257 | 0 | 0 | — | 251,257 |
| `advance` | 46 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 51 | `CALL_1` (84) | other | 251,255 | 0 | 0 | — | 251,255 |
| `advance` | 52 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 57 | `CALL_1` (84) | other | 251,258 | 0 | 0 | — | 251,258 |
| `advance` | 58 | `CALL_1` (84) | other | 251,256 | 0 | 0 | — | 251,256 |
| `advance` | 64 | `JUMP` (28) | other | 251,257 | 0 | 0 | — | 251,257 |
| `advance` | 66 | `JUMP` (28) | other | 125,627 | 0 | 0 | — | 125,627 |
| `advance` | 71 | `CALL_1` (84) | other | 125,628 | 0 | 0 | — | 125,628 |
| `advance` | 72 | `CALL_1` (84) | other | 125,629 | 0 | 0 | — | 125,629 |
| `advance` | 76 | `CALL_1` (84) | other | 125,628 | 0 | 0 | — | 125,628 |
| `advance` | 77 | `CALL_1` (84) | other | 125,628 | 0 | 0 | — | 125,628 |
| `advance` | 81 | `CALL_1` (84) | other | 125,627 | 0 | 0 | — | 125,627 |
| `advance` | 82 | `CALL_1` (84) | other | 125,628 | 0 | 0 | — | 125,628 |
| `advance` | 87 | `JUMP` (28) | other | 125,629 | 0 | 0 | — | 125,629 |
| `advance` | 88 | `RETURN` (3) | boundary | 4,974,874 | 4,974,874 | 4,974,874 | — | 0 |
| `energy` | 30 | `CALL_1` (84) | other | 1 | 0 | 0 | — | 1 |
| `energy` | 45 | `DIVIDE` (12) | boundary | 20 | 0 | 0 | nonreturn 20 | 0 |
| `energy` | 48 | `JUMP` (28) | other | 1 | 0 | 0 | — | 1 |
| `energy` | 51 | `RETURN` (3) | boundary | 2 | 2 | 2 | — | 0 |
| `main` | 7 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 15 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 27 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 31 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 49 | `CALL` (53) | other | 5,000,000 | 0 | 0 | nonreturn 5,000,000 | 0 |
| `main` | 51 | `JUMP` (28) | other | 25,126 | 0 | 0 | — | 25,126 |
| `main` | 63 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 67 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `make-vec` | 4 | `CALL` (53) | other | 7 | 0 | 0 | nonreturn 7 | 0 |
| `make-vec` | 15 | `RETURN` (3) | boundary | 7 | 7 | 0 | caller_not_native 7 | 0 |
| `offset-momentum` | 22 | `DIVIDE` (12) | boundary | 1 | 0 | 0 | nonreturn 1 | 0 |
| `offset-momentum` | 26 | `DIVIDE` (12) | boundary | 1 | 0 | 0 | nonreturn 1 | 0 |
| `offset-momentum` | 30 | `DIVIDE` (12) | boundary | 1 | 0 | 0 | nonreturn 1 | 0 |

## fannkuch

The generated boundary is almost entirely `count-flips` RETURN; all 3,628,800 at PC 26 successfully continue natively. VM exits are dominated instead by non-boundary exits, particularly `fannkuch-core` PC 28 and PC 20.

Generated boundary sites **3,628,801** = work-profile **3,628,801**; actual refusal/VM exits **13,492,902** = work-profile **13,492,902**. Deferred pops **3,628,801**, continued natively **3,628,800**, interrupts **1,735,525**.

VM-exit reasons: disabled 0; observer 0; nonreturn 13,492,901; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 1; mask 0; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `count-flips` | 4 | `CALL_1` (84) | other | 183,160 | 0 | 0 | — | 183,160 |
| `count-flips` | 7 | `JUMP` (28) | other | 181,934 | 0 | 0 | — | 181,934 |
| `count-flips` | 9 | `CALL_I` (83) | other | 18,241 | 0 | 0 | — | 18,241 |
| `count-flips` | 16 | `CALL_1` (84) | other | 290,673 | 0 | 0 | — | 290,673 |
| `count-flips` | 17 | `CALL_1` (84) | other | 291,148 | 0 | 0 | — | 291,148 |
| `count-flips` | 22 | `JUMP` (28) | other | 291,879 | 0 | 0 | — | 291,879 |
| `count-flips` | 24 | `CALL_I` (83) | other | 111,447 | 0 | 0 | — | 111,447 |
| `count-flips` | 25 | `JUMP` (28) | other | 111,450 | 0 | 0 | — | 111,450 |
| `count-flips` | 26 | `RETURN` (3) | boundary | 3,628,800 | 3,628,800 | 3,628,800 | — | 0 |
| `fannkuch-core` | 17 | `JUMP` (28) | other | 13,005 | 0 | 0 | — | 13,005 |
| `fannkuch-core` | 20 | `CALL` (53) | other | 3,628,800 | 0 | 0 | nonreturn 3,628,800 | 0 |
| `fannkuch-core` | 28 | `CALL_1` (84) | other | 9,864,101 | 0 | 0 | nonreturn 9,864,101 | 0 |
| `fannkuch-core` | 37 | `CALL_I` (83) | other | 31,445 | 0 | 0 | — | 31,445 |
| `fannkuch-core` | 42 | `CALL_1` (84) | other | 49,195 | 0 | 0 | — | 49,195 |
| `fannkuch-core` | 45 | `JUMP` (28) | other | 49,570 | 0 | 0 | — | 49,570 |
| `fannkuch-core` | 47 | `CALL_1` (84) | other | 31,666 | 0 | 0 | — | 31,666 |
| `fannkuch-core` | 50 | `CALL_1` (84) | other | 31,276 | 0 | 0 | — | 31,276 |
| `fannkuch-core` | 54 | `JUMP` (28) | other | 18,196 | 0 | 0 | — | 18,196 |
| `fannkuch-core` | 56 | `JUMP` (28) | other | 13,204 | 0 | 0 | — | 13,204 |
| `fannkuch-core` | 58 | `JUMP` (28) | other | 18,036 | 0 | 0 | — | 18,036 |
| `fannkuch-core` | 59 | `RETURN` (3) | boundary | 1 | 1 | 0 | caller_not_native 1 | 0 |

## mandelbrot

Every generated boundary is `mandel-iter` RETURN PC 22. Every deferred pop succeeds, but the caller has no native descriptor, so all 2,560,000 become VM exits in the caller.

Generated boundary sites **2,560,000** = work-profile **2,560,000**; actual refusal/VM exits **2,560,000** = work-profile **2,560,000**. Deferred pops **2,560,000**, continued natively **0**, interrupts **306,388**.

VM-exit reasons: disabled 0; observer 0; nonreturn 0; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 2,560,000; mask 0; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `mandel-iter` | 21 | `JUMP` (28) | other | 306,388 | 0 | 0 | — | 306,388 |
| `mandel-iter` | 22 | `RETURN` (3) | boundary | 2,560,000 | 2,560,000 | 0 | caller_not_native 2,560,000 | 0 |

## fasta

The dominant generated boundary is `select-char` TAILCALL PC 19, not a return. Actual VM exits are dominated by non-boundary `select-char` PC 9; almost all executor stops are non-return refusals.

Generated boundary sites **5,617,245** = work-profile **5,617,245**; actual refusal/VM exits **28,703,203** = work-profile **28,703,203**. Deferred pops **3**, continued natively **0**, interrupts **176,081**.

VM-exit reasons: disabled 0; observer 0; nonreturn 28,703,200; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 3; mask 0; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `cumulative` | 1 | `MAKE_ARRAY` (64) | boundary | 2 | 0 | 0 | nonreturn 2 | 0 |
| `cumulative` | 9 | `CALL` (53) | other | 19 | 0 | 0 | nonreturn 19 | 0 |
| `cumulative` | 12 | `RETURN` (3) | boundary | 2 | 2 | 0 | caller_not_native 2 | 0 |
| `emit-random` | 3 | `CALL` (53) | other | 2 | 0 | 0 | nonreturn 2 | 0 |
| `emit-random` | 10 | `CALL` (53) | other | 5,600,000 | 0 | 0 | nonreturn 5,600,000 | 0 |
| `emit-random` | 21 | `CALL` (53) | other | 93,333 | 0 | 0 | nonreturn 93,333 | 0 |
| `emit-random` | 30 | `JUMP` (28) | other | 28,359 | 0 | 0 | — | 28,359 |
| `emit-random` | 36 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `emit-random` | 42 | `RETURN_NIL` (4) | boundary | 1 | 1 | 0 | caller_not_native 1 | 0 |
| `emit-repeat` | 7 | `CALL_I` (83) | other | 287 | 0 | 0 | nonreturn 287 | 0 |
| `emit-repeat` | 13 | `REMAINDER` (15) | boundary | 17,220 | 0 | 0 | nonreturn 17,220 | 0 |
| `emit-repeat` | 19 | `JUMP` (28) | other | 85 | 0 | 0 | — | 85 |
| `emit-repeat` | 23 | `CALL` (53) | other | 287 | 0 | 0 | nonreturn 287 | 0 |
| `emit-repeat` | 30 | `JUMP` (28) | other | 2 | 0 | 0 | — | 2 |
| `emit-repeat` | 36 | `CALL_1` (84) | other | 117 | 0 | 0 | — | 117 |
| `emit-repeat` | 38 | `CALL_1` (84) | other | 23,216 | 0 | 0 | nonreturn 23,216 | 0 |
| `emit-repeat` | 44 | `JUMP` (28) | other | 117 | 0 | 0 | — | 117 |
| `emit-repeat` | 49 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `emit-repeat` | 55 | `REMAINDER` (15) | boundary | 20 | 0 | 0 | nonreturn 20 | 0 |
| `emit-repeat` | 65 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `select-char` | 6 | `CALL_1` (84) | other | 87,828 | 0 | 0 | — | 87,828 |
| `select-char` | 9 | `CALL_1` (84) | other | 17,368,811 | 0 | 0 | nonreturn 17,368,811 | 0 |
| `select-char` | 12 | `JUMP` (28) | other | 59,573 | 0 | 0 | — | 59,573 |
| `select-char` | 19 | `TAILCALL` (54) | boundary | 5,600,000 | 0 | 0 | nonreturn 5,600,000 | 0 |

## spectralnorm

The 41 boundaries and 66 VM exits are tiny compared with 18,242,450 executor interrupts; returns split between entrance-frame refusal and successful pops into non-native callers. Interrupts are not VM exits in the work-profile counter.

Generated boundary sites **41** = work-profile **41**; actual refusal/VM exits **66** = work-profile **66**. Deferred pops **20**, continued natively **0**, interrupts **18,242,450**.

VM-exit reasons: disabled 0; observer 0; nonreturn 26; entrance_tail_root 20; c_caller 0; caller_word 0; budget 0; caller_not_native 20; mask 0; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `Atu` | 10 | `CALL` (53) | other | 3,040,201 | 0 | 0 | — | 3,040,201 |
| `Atu` | 11 | `CALL_1` (84) | other | 3,040,200 | 0 | 0 | — | 3,040,200 |
| `Atu` | 15 | `JUMP` (28) | other | 3,040,202 | 0 | 0 | — | 3,040,202 |
| `Atu` | 18 | `JUMP` (28) | other | 553 | 0 | 0 | — | 553 |
| `Atu` | 19 | `RETURN` (3) | boundary | 20 | 0 | 0 | entrance_tail_root 20 | 0 |
| `Au` | 10 | `CALL` (53) | other | 3,040,203 | 0 | 0 | — | 3,040,203 |
| `Au` | 11 | `CALL_1` (84) | other | 3,040,198 | 0 | 0 | — | 3,040,198 |
| `Au` | 15 | `JUMP` (28) | other | 3,040,203 | 0 | 0 | — | 3,040,203 |
| `Au` | 18 | `JUMP` (28) | other | 552 | 0 | 0 | — | 552 |
| `Au` | 19 | `RETURN` (3) | boundary | 20 | 20 | 0 | caller_not_native 20 | 0 |
| `main` | 7 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 11 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 15 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 19 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 27 | `CALL` (53) | other | 10 | 0 | 0 | nonreturn 10 | 0 |
| `main` | 31 | `CALL` (53) | other | 10 | 0 | 0 | nonreturn 10 | 0 |
| `main` | 39 | `CALL_1` (84) | other | 28 | 0 | 0 | — | 28 |
| `main` | 40 | `CALL_1` (84) | other | 28 | 0 | 0 | — | 28 |
| `main` | 43 | `CALL_1` (84) | other | 27 | 0 | 0 | — | 27 |
| `main` | 44 | `CALL_1` (84) | other | 27 | 0 | 0 | — | 27 |
| `main` | 48 | `JUMP` (28) | other | 28 | 0 | 0 | — | 28 |
| `main` | 49 | `DIVIDE` (12) | boundary | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 55 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |

## k-nucleotide

Only eight generated boundaries occur. The dominant VM exits are non-boundary CALL sites, especially `count-specific` PC 11; boundary counts do not describe the main crossing cost.

Generated boundary sites **8** = work-profile **8**; actual refusal/VM exits **15,979,888** = work-profile **15,979,888**. Deferred pops **8**, continued natively **5**, interrupts **111,389**.

VM-exit reasons: disabled 0; observer 0; nonreturn 15,979,885; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 1; mask 2; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `count-kmers` | 3 | `CALL` (53) | other | 2 | 0 | 0 | nonreturn 2 | 0 |
| `count-kmers` | 12 | `CALL` (53) | other | 3,999,999 | 0 | 0 | nonreturn 3,999,999 | 0 |
| `count-kmers` | 18 | `RETURN` (3) | boundary | 2 | 2 | 0 | mask 2 | 0 |
| `count-specific` | 11 | `CALL` (53) | other | 9,999,962 | 0 | 0 | nonreturn 9,999,962 | 0 |
| `count-specific` | 16 | `JUMP` (28) | other | 50,252 | 0 | 0 | — | 50,252 |
| `count-specific` | 20 | `RETURN` (3) | boundary | 5 | 5 | 5 | — | 0 |
| `extract-three` | 11 | `CALL_1` (84) | other | 20,434 | 0 | 0 | — | 20,434 |
| `extract-three` | 29 | `CALL` (53) | other | 3 | 0 | 0 | nonreturn 3 | 0 |
| `extract-three` | 33 | `CALL` (53) | other | 3 | 0 | 0 | nonreturn 3 | 0 |
| `extract-three` | 37 | `CALL_1` (84) | other | 10,215 | 0 | 0 | — | 10,215 |
| `extract-three` | 40 | `CALL_1` (84) | other | 10,051 | 0 | 0 | — | 10,051 |
| `extract-three` | 43 | `CALL` (53) | other | 1,979,902 | 0 | 0 | nonreturn 1,979,902 | 0 |
| `extract-three` | 45 | `JUMP` (28) | other | 20,437 | 0 | 0 | — | 20,437 |
| `extract-three` | 47 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 4 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 10 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 18 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 30 | `CALL` (53) | other | 5 | 0 | 0 | nonreturn 5 | 0 |
| `main` | 34 | `CALL` (53) | other | 5 | 0 | 0 | nonreturn 5 | 0 |
| `main` | 39 | `RETURN_NIL` (4) | boundary | 1 | 1 | 0 | caller_not_native 1 | 0 |

## revcomp

Only five generated boundaries occur. VM exits are overwhelmingly non-boundary CALL sites in `main` and `emit-reverse-complement`; the boundary count is not a proxy for these VM exits.

Generated boundary sites **5** = work-profile **5**; actual refusal/VM exits **8,026,583** = work-profile **8,026,583**. Deferred pops **2**, continued natively **0**, interrupts **101,176**.

VM-exit reasons: disabled 0; observer 0; nonreturn 8,026,581; entrance_tail_root 0; c_caller 0; caller_word 0; budget 0; caller_not_native 1; mask 1; revalidation 0; other 0.

| Definition | PC | Opcode | Kind | Stops | Pop | Continued | VM reasons | Interrupt |
|---|---:|---|---|---:|---:|---:|---|---:|
| `emit-reverse-complement` | 6 | `CALL_1` (84) | other | 20,102 | 0 | 0 | — | 20,102 |
| `emit-reverse-complement` | 8 | `CALL_1` (84) | other | 20,101 | 0 | 0 | — | 20,101 |
| `emit-reverse-complement` | 11 | `CALL` (53) | other | 3,959,797 | 0 | 0 | nonreturn 3,959,797 | 0 |
| `emit-reverse-complement` | 19 | `CALL` (53) | other | 66,666 | 0 | 0 | nonreturn 66,666 | 0 |
| `emit-reverse-complement` | 22 | `JUMP` (28) | other | 20,100 | 0 | 0 | — | 20,100 |
| `emit-reverse-complement` | 28 | `TAILCALL` (54) | boundary | 2 | 0 | 0 | nonreturn 2 | 0 |
| `emit-reverse-complement` | 29 | `RETURN_NIL` (4) | boundary | 1 | 1 | 0 | mask 1 | 0 |
| `main` | 4 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 9 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 17 | `CALL_1` (84) | other | 20,434 | 0 | 0 | — | 20,434 |
| `main` | 22 | `CALL_1` (84) | other | 2 | 0 | 0 | nonreturn 2 | 0 |
| `main` | 39 | `CALL` (53) | other | 74 | 0 | 0 | nonreturn 74 | 0 |
| `main` | 41 | `JUMP` (28) | other | 1 | 0 | 0 | — | 1 |
| `main` | 49 | `CALL` (53) | other | 3 | 0 | 0 | nonreturn 3 | 0 |
| `main` | 56 | `CALL` (53) | other | 4,000,000 | 0 | 0 | nonreturn 4,000,000 | 0 |
| `main` | 58 | `JUMP` (28) | other | 20,437 | 0 | 0 | — | 20,437 |
| `main` | 61 | `CALL_1` (84) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `main` | 68 | `TAILCALL` (54) | boundary | 1 | 0 | 0 | nonreturn 1 | 0 |
| `make-complement-table` | 4 | `CALL` (53) | other | 1 | 0 | 0 | nonreturn 1 | 0 |
| `make-complement-table` | 11 | `JUMP` (28) | other | 1 | 0 | 0 | — | 1 |
| `make-complement-table` | 19 | `CALL_1` (84) | other | 16 | 0 | 0 | nonreturn 16 | 0 |
| `make-complement-table` | 23 | `CALL_1` (84) | other | 16 | 0 | 0 | nonreturn 16 | 0 |
| `make-complement-table` | 34 | `RETURN` (3) | boundary | 1 | 1 | 0 | caller_not_native 1 | 0 |

## Verbatim scratch patch

Applied only in the archived checkout. This diagnostic patch is not a production implementation.

```diff
--- a/src/core/vm.c
+++ b/src/core/vm.c
@@ -59,6 +59,43 @@
 #include <sys/stat.h>
 #include <sys/types.h>
 #include <unistd.h>
+#endif
+
+/* AI-authored scratch-only, single-thread diagnostic counters. */
+#ifdef BENDER_NATIVE_EXECUTORS
+enum bc_reason { BC_CONT, BC_DISABLED, BC_OBSERVER, BC_NONRETURN, BC_FRAME,
+    BC_C_CALLER, BC_CALL_WORD, BC_BUDGET, BC_NO_NATIVE, BC_MASK, BC_REVALIDATE,
+    BC_INTERRUPT, BC_OTHER, BC_NREASONS };
+static const char *bc_names[] = {"continued", "disabled", "observer", "nonreturn", "entrance_tail_root", "c_caller", "caller_word", "budget", "caller_not_native", "mask", "revalidation", "interrupt", "other"};
+typedef struct { char name[160]; int pc, op, boundary; unsigned long long count, pop, reasons[BC_NREASONS]; } BCRow;
+static BCRow bc_rows[8192]; static int bc_n, bc_mark, bc_overflow, bc_registered;
+void bc_boundary(void) { bc_mark = 1; }
+static void bc_dump(void) {
+    fprintf(stderr, "BC overflow=%d rows=%d\n",bc_overflow,bc_n);
+    for (int i=0;i<bc_n;i++) { BCRow *r=&bc_rows[i];
+        fprintf(stderr,"BC site=%s pc=%d op=%d boundary=%d count=%llu pop=%llu",r->name,r->pc,r->op,r->boundary,r->count,r->pop);
+        for(int j=0;j<BC_NREASONS;j++) fprintf(stderr," %s=%llu",bc_names[j],r->reasons[j]);
+        fputc('\n',stderr);
+    }
+}
+static BCRow *bc_row(BenderFuncDef *d, uint32_t *pc, int boundary) {
+    const char *name = d->name ? (const char *)d->name : "<anonymous>";
+    int pos=(int)(pc-d->bytecode), op=*pc & 255;
+    for(int i=0;i<bc_n;i++) if(bc_rows[i].pc==pos && bc_rows[i].op==op && bc_rows[i].boundary==boundary && !strcmp(name,bc_rows[i].name)) return &bc_rows[i];
+    if(bc_n==8192) { bc_overflow=1; return NULL; }
+    BCRow *r=&bc_rows[bc_n++]; snprintf(r->name,sizeof(r->name),"%s",name); r->pc=pos; r->op=op; r->boundary=boundary; return r;
+}
+static int bc_refusal(BenderFiber *f, uint32_t *pc) {
+    if(!bender_vm.native_continuation) return BC_DISABLED;
+    if((f->flags & BENDER_FIBER_BREAKPOINT) || bender_vm.profile_table) return BC_OBSERVER;
+    if((*pc & 255)!=JOP_RETURN && (*pc & 255)!=JOP_RETURN_NIL) return BC_NONRETURN;
+    BenderStackFrame *frame=bender_fiber_frame(f);
+    if((frame->flags & (BENDER_STACKFRAME_ENTRANCE|BENDER_STACKFRAME_TAILCALL)) || f->frame==0 || frame->prevframe<BENDER_FRAME_SIZE) return BC_FRAME;
+    BenderStackFrame *c=(BenderStackFrame *)(f->data+frame->prevframe-BENDER_FRAME_SIZE);
+    if(!c->func || !c->pc) return BC_C_CALLER;
+    if((*c->pc & 255)!=JOP_CALL && !bender_superop_is_call_op(*c->pc & 255)) return BC_CALL_WORD;
+    return BC_OTHER;
+}
 #endif
 
 /* Virtual registers
@@ -617,14 +654,18 @@
  * frame as an ordinary two-frame Bender chain. */
 BENDER_HOT static BenderNativeStep bender_native_trampoline(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
     int budget = BENDER_NATIVE_CHAIN_BUDGET;
+    if (!bc_registered) { atexit(bc_dump); bc_registered=1; }
     BenderNativePrivateContext private_ctx;
     int private_active = bender_native_private_enabled();
     if (private_active) bender_native_private_context_init(&private_ctx);
     for (;;) {
         BenderNativeStep step;
+        bc_mark=0;
         if (!private_active || !bender_native_private_dispatch(f, d, pc, &private_ctx, &step))
             step = d->native_code->execute(f, d, pc);
-        if (step == BENDER_NATIVE_INTERRUPT) return step;
+        BCRow *row = step == BENDER_NATIVE_FRAME ? NULL : bc_row(d, *pc, bc_mark);
+        if (row) row->count++;
+        if (step == BENDER_NATIVE_INTERRUPT) { if(row) row->reasons[BC_INTERRUPT]++; return step; }
         if (step == BENDER_NATIVE_FRAME) {
             /* Chain DOWN: bender_native_call_enter already pushed the callee
              * frame and did JOP_CALL's GC check. */
@@ -632,7 +673,9 @@
             /* Chain UP: the executor stopped at an unexecuted ret/retn.
              * ret_pop refuses (touching nothing) for anything the VM must
              * own, in which case this is an ordinary boundary exit. */
-            if (!bender_native_ret_pop_deferred(f, pc)) return BENDER_NATIVE_VM;
+            int refusal = bc_refusal(f, *pc);
+            if (!bender_native_ret_pop_deferred(f, pc)) { if(row) row->reasons[refusal]++; return BENDER_NATIVE_VM; }
+            if(row) row->pop++;
             /* Keep the committed CALL visible to the collector, matching
              * JOP_RETURN; only the local resume pointer is CALL+1 here. */
             BENDER_NATIVE_RETURN_GC_HOOK(f, 1, 0);
@@ -642,6 +685,7 @@
             bender_fiber_frame(f)->pc = *pc;
         }
         if (--budget <= 0) {
+            if(row) row->reasons[BC_BUDGET]++;
             bender_native_reason_tick(BENDER_NATIVE_REASON_BUDGET);
             BENDER_NATIVE_PRIVATE_BUDGET_HOOK(f, *pc, BENDER_NATIVE_CHAIN_BUDGET);
             return BENDER_NATIVE_VM;
@@ -650,12 +694,12 @@
          * two comparisons unless the epoch moved -- and if a collection or
          * finalizer moved it, re-proving is exactly what must happen. */
         d = bender_stack_frame(f->data + f->frame)->func->def;
-        if (NULL == d->native_code) return BENDER_NATIVE_VM;
-        if (!bender_native_region_allowed(d->native_code, (uint32_t)(*pc - d->bytecode)))
-            return BENDER_NATIVE_VM;
+        if (NULL == d->native_code) { if(row) row->reasons[BC_NO_NATIVE]++; return BENDER_NATIVE_VM; }
+        if (!bender_native_region_allowed(d->native_code, (uint32_t)(*pc - d->bytecode))) { if(row) row->reasons[BC_MASK]++; return BENDER_NATIVE_VM; }
         if ((d->native_verified != d->native_code ||
                 d->native_verified_epoch != bender_vm.native_epoch) &&
-                !bender_native_revalidate(d)) return BENDER_NATIVE_VM;
+                !bender_native_revalidate(d)) { if(row) row->reasons[BC_REVALIDATE]++; return BENDER_NATIVE_VM; }
+        if(row) row->reasons[BC_CONT]++;
     }
 }
 #endif
--- a/tools/loop-executor.ben
+++ b/tools/loop-executor.ben
@@ -558,7 +558,7 @@
        "NX_ENTRY();"
        "\n#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)"
        "\n#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)"
-       "\n#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)"
+       "\n#define NX_BOUNDARY(K) do { extern void bc_boundary(void); bc_boundary(); NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)"
        # int32-domain guard for the bitwise family: number, integral, and
        # representable in int32. Integral doubles pass (Bender accepts
        # them); anything else exits to the VM at the original PC so the
```
