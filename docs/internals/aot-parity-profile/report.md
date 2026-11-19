# Exclusive CPU profile: resident Mandelbrot and SBCL inline

AI-authored on-host profiling under user direction, no optimization. Frozen Bender executable, SBCL executable and FASL hashes matched prior manifest. All checked launches produced the complete N1600 PBM SHA-256 `b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1`. No concurrent workload was intentionally run. Protocol, collection logs, launch wrapper, full raw traces/XML and reproducible category script are in this directory. Profile samples are first/leaf frames, not inclusive call-tree counts, and not an additive attribution of the elapsed-time gap.

## Tool constraints and method

Unprivileged `/usr/bin/sample` attach was unreliable for subsecond targets: 12/12 Bender sample files existed but 3 had no samples, and 1/12 SBCL attach failed while 11 were empty. A pilot accidentally blocked on an undrained pipe; it is explicitly excluded. The final series directed stdout to regular temporary files. An unprivileged launch-based Instruments `Time Profiler` (`xctrace`) alternative produced the useful results: each executable ran serially, with output redirected to a regular file by an exec wrapper. The first exploratory xctrace direct-redirection did not preserve PBM output (only diagnostic stderr), so it is not used. Four output-checked launch traces were taken in Bender/SBCL/SBCL/Bender order. A fifth SBCL run additionally wrote its **own-process** `GAME-MAIN` disassembly to a separate file before execution; that startup instrumentation can bias its overall sample composition, but proves this run's code range. All CPU tables set record-waiting-threads=0; categories below use `Running` rows only. The trace sample weight is not a measured time slice. Periodic sampling, process startup, profiler launch overhead, skew and short runs limit inference.

## Exclusive samples by trace

Two Bender traces contained 671 and 653 running samples. First/second count (% of that trace):

| Top-PC category | Trace 1 | Trace 2 |
|---|---:|---:|
| VM `run_vm` outer/dispatch | 153 (22.8%) | 119 (18.2%) |
| PC0 mixed capture/guards/frame publication | 102 (15.2%) | 107 (16.4%) |
| Poll helper | 74 (11.0%) | 84 (12.9%) |
| PC0 FP arithmetic/escape | 63 (9.4%) | 49 (7.5%) |
| Native call/return/transition | 56 (8.3%) | 51 (7.8%) |
| Generic resume executor | 43 (6.4%) | 58 (8.9%) |
| Capture validation helper | 26 (3.9%) | 19 (2.9%) |
| PC0 poll seam and publication | 18 (2.7%) | 28 (4.3%) |
| Other PC0 | 26 (3.9%) | 36 (5.5%) |
| TLS helper, attributed only by caller below | 59 (8.8%) | 54 (8.3%) |
| Other runtime/system | 51 (7.6%) | 46 (7.0%) |
| Unresolved | 0 | 2 (0.3%) |

Classification is mutually exclusive, and the mixed PC0 range explicitly includes capture validation preparation, bound tests and frame publication: it is **not** a measurement of publication alone. PC0 addresses are ASLR-normalized against each trace's image load address, and ARM64 sample PCs normalize their low tagged bits. The full per-PC counts and categories are in [analysis2.json](analysis2.json); linked `__text_hot` disassembly is [text-hot.asm](text-hot.asm). Frequent `run_vm` PCs 0x1000af51c (15/16 samples) and 0x1000af4e8 (8/trace 2 lower) are bytecode dispatch-table loads followed by indirect branch. Other VM PCs span different handlers and polls; no unique opcode or pure call cost is asserted.

Immediate caller of `_tlv_get_addr` in the two traces: PC0 33/25, native trampoline 9/11, generic resume 4/4, VM 3/7, others 10/7. The PC0 caller itself spans telemetry flush and other TLS sites, so these are **not** assigned as poll or telemetry overhead. Stack unwinding in generated code may be incomplete.

Two unmodified SBCL inline launch traces had 203/211 running samples. 170/171 fell within address range corresponding to the earlier separate-process FASL disassembly; this mapping alone is tentative. In the separate output-checked same-process disassembly witness, `GAME-MAIN` origin was 0x80053c0210, its recurrence/backedge range 0x80053c05ec..0x80053c062c, and 167 of 212 running samples were in that exact range; 8 were elsewhere in the same function, 32 in other named/unknown regions, 5 had no resolved frame. The SBCL JIT/FASL addresses are not OS-symbolized. Dynamic code addresses can move; same-process evidence only proves that witness run, not a fixed address guarantee for the first two traces. `sbcl-proof.asm` and `sbcl-proof-cpu.xml` retain the evidence.

## Ranked investigation candidates, not optimization claims

1. **Outer bytecode dispatch and Bender/native call boundaries:** VM and transition are material in both traces. Investigate a general verified caller/known-callee path on an independent ordinary workload as well as Mandelbrot; safety gates include call identity, escape, interrupt and frame materialization. A large VM sample bucket combines many instructions and cannot promise a specific speedup.
2. **Poll/TLS path:** poll helper and TLS are significant but distinct; investigate a reusable semantically identical poll fast path or helper-call overhead, with every quantum decrement, auto-suspend, interrupt PC and telemetry retained. Test an independent polling-heavy workload; do not hoist/remove polls or infer all TLS is poll-related.
3. **Capture checks and publication:** mixed PC0/capture helper counts motivate examining redundant checks or proven safe observation-seam stores, but live capture alias/mutation and frame visibility make blanket removal unsafe. Independent captured-binding loops are required for generality. Keep separate counterfactual arms.

The FP recurrence is demonstrably register-carried, but its 7–9% sampled exclusive PC share is not evidence it is unimportant in a different workload, and sample fractions do not imply milliseconds recoverable or additive percentages of the Bender/SBCL gap. Small two-trace denominators and system/environment effects further limit ranking certainty.
