# Phase 4: validation work dominates the observed private-call profile

AI-authored workload, harness, attribution and experiment; user-directed. Baseline `0ac9bd02`; no production change. [Protocol](native-call-residual-protocol.md) and [raw evidence](native-call-residual-evidence/).

## Result

Keeping the existing private ABI off is still the right default. Making the surrounding computation larger did not recover the loss. More importantly, the added work was observable: each completed private packet issued **15 full structural matches and 15 generic bytecode-verifier calls**. The public path issued zero of either in the warmed counted region; this does **not** mean it skipped cached, structure-only revalidation.

| Case | Public median | Private median | Private/public elapsed GM (95% paired interval) | Process retired instructions ratio |
|---|---:|---:|---:|---:|
| Light: arithmetic around one packet per iteration | 9.869 ms | 77.962 ms | 7.879 [7.671, 8.084] | 6.027 |
| Rich: two dependent packets, branch and carry | 23.332 ms | 161.336 ms | 6.946 [6.783, 7.076] | 6.392 |
| Direct: same result as light, no private packet | 4.605 ms | 7.472 ms | 1.609 [1.550, 1.666] | 1.196 |

This is one same-binary experiment on an Apple M2 Pro, macOS 26.6.2, with Apple Clang using strict binary64 and `-mcpu=apple-m1`. The option policy is in the protocol/build log. The interval is 32 full outer calls of 4,096 iterations each; two warm full calls are outside it. Process PMU includes startup and those calls. All 54 timed/warmup children passed; all nine no-clock preflight and nine separate attribution children passed. The independent offline audit exactly recomputed all nine statistics and checked 118 sealed inputs. First diagnostic build/harness errors were resolved before sealing: invalid C in the initial driver and an attachment assertion applied after legitimate lazy attachment. No timed observation was retried or replaced. The offline script required a Python newer than the system 3.9 for `zip(strict=True)`; rerunning the audit under Homebrew Python did not relaunch any workload.

## Coverage and attribution

The ordinary-source producer emitted six public descriptors, three private sidecars (two leaves and the five-PC edge), and no Tier A kernels or selected outer continuations. The outer loops have native regions but exit at their ordinary call sites. The exact private ABI did **not** generalize to the full outer callers. Direct has attached native outer/leaf descriptors in both public/private modes, no edge sidecar on its caller, and never produces a packet. It measures the cost of private mode being enabled on this path; it is not a like-for-like timing estimate of the packet by subtracting it from either other row.

| Counted region (separate untimed build) | Completed packets | Full matches | Generic verifier entries | VM dispatches, public → private |
|---|---:|---:|---:|---:|
| Light, private | 131,072 | 1,966,080 | 1,966,080 | 262,176 → 131,104 |
| Rich, private | 262,144 | 3,932,160 | 3,932,160 | 524,320 → 262,176 |
| Direct, private | 0 | 0 | 0 | 131,104 → 131,104 |

The interpreter controls match the independent fixed-point oracles. Public and private had identical continuation, return and interpreted function-call counts within each case. Private removes some VM dispatches yet does much more measured work. No probe counters or hook symbols are linked into the timed binary. Counts are not exclusive cycles.

On the actual timed linked image, `bender_native_matches` calls `native_structure_matches`, and on success calls `bender_verify`. The edge core has a generated explicit full match at `0x100002048` after PUSH; it is not the only match. Source and linked path review accounts for 15: entry dispatch (1), prepare (1), PUSH before/after collection (2), generated post-PUSH match (1), CALL pending/callee proof (2), ARGS dispatch/args/result each validating two frames (6), RESULT dispatch/take each validating caller (2). Code epochs alone cannot justify dropping any post-collection checks. `bender_native_revalidate` outside this tally is distinct from the full matcher.

Advisory `/usr/bin/sample` on the uninstrumented rich private mode captured 843 main-thread samples. Top-of-stack examples: `bender_verify` 187, `native_structure_matches` 143, `private_frame` 134 and `_tlv_get_addr` 124. Together the first three account for 464 of 843 samples. This is directional evidence, not a treatment-specific cycle decomposition or a precise speedup bound. Public sampling returned no usable stacks despite utility status zero; do not compare sample percentages between the modes.

## Phase 5 priority

1. **First: separate the redundant generic verification work from the necessary live comparisons.** The registration-time bounded two-/five-word shape already establishes instruction/slot/terminator well-formedness if the live fields and all words still match the immutable descriptor. Investigate using that proof with fresh exact comparisons and retained debug symbol-map validation. It removes repeated proof work without trusting an epoch across GC or weakening any frame, PC, policy or boxed-value checks. This is a design candidate, not an implemented optimization.
2. **Next: investigate no-packet dispatch overhead independently.** Direct regression with zero packets and the linked private dispatch/TLS/lookup path implicate overhead outside the packet, but this experiment does not isolate the marginal cost of individual branches, lookup or TLS accesses.
3. More general loop residency and inlining still need their own proofs. Avoid widening the ABI or prioritizing numeric wrapping simply to make the demonstration look faster. No new SBCL parity claim.
