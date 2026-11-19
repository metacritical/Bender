# Diagnostic lowering variant manifest

AI-authored implementation and tests under user direction. These are **attribution experiments, not production optimizations**. No compiler/runtime source, benchmark source, or archived binary was modified; no timings are collected by these scripts. Terra owns timing and analysis separately.

## Reproduce

From the repository root, on this Darwin arm64 machine with the pinned archive available:

```sh
python3 docs/internals/mandel-cost/build_variants.py
python3 docs/internals/mandel-cost/verify_variants.py
```

The build script creates a **new unique scratch directory**, compiles with the archived AOT driver's `-O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off` flags, links the pinned archived `libbender.a`, and writes `manifest.json`. Running it again creates a different diagnostic cohort and replaces the manifest: do not do that during another agent's measurement. The frozen binaries themselves are never rebuilt by verification. The scripts need only Python's standard library, Apple clang, `nm`, `diff`, and `otool`.

Inputs include `/tmp/bender-clbg-hyr8MRI1/images/mandelbrot/default.c`, sibling `default-native/native.c`, archived headers and runtime library. All input/binary hashes, commands, parity digests, assembly and diffs are manifest-linked. `B` is the same-source same-runtime fresh rebuild, **not binary-identical** to the original executable. Always retain original-vs-B as the build/layout control.

## Controls and interpretation

| Name/factor | Intervention | Interpretation |
| --- | --- | --- |
| Original | Exact previous executable | Existing lowering baseline |
| B | Rebuild exact generated source with pinned archive | Rebuild/link/layout control |
| Tn | `BENDER_NATIVE_TELEMETRY=0` in image/native translation units | Native telemetry only; runtime counters remain enabled |
| W | PC0 noinline fast clone, untouched noinline arbitrary-PC resume clone, entry wrapper | Wrapper/clone layout control for all W_* contrasts |
| G | On PC0, check numeric cr/ci and closed [-2,2] bounds; retain per-iteration captured-limit number check; omit redundant produced-number guards | Preserving only for the guarded arithmetic region, falling back before effects when gate refuses |
| C | Read/validate **actual** captured limit on first loop visit, reuse that boxed value on subsequent visits | Benchmark-conditioned, not hard-coded 50; relaxing if captured binding mutates during a native invocation |
| P | Omit native backedge poll | Explicitly semantics-relaxing: quantum/interruption opportunity and accounting removed |
| F | Copy 11 boxed slots into local C array; spill all slots on **every** return, including interrupt/fallback | Preserving for this nonallocating executor's observed helpers; permits compiler scalar replacement, not guaranteed all-register residency |
| D | PC0 clone goes directly to L0 rather than its switch | Entry/resume dispatch contrast, **not arithmetic-bytecode dispatch**; arbitrary-PC entries still use original switch |
| Q | Return to VM at PC3 after every backedge poll, fast and resume clones | Reverse intervention: additional interpreter/native boundaries; **not estimate of existing boundary cost** |

Individual controls are `W_G`, `W_C`, `W_P`, `W_F`, `W_D`, `W_Q`, `W_Tn`. Combined stack is `W_GC`, `W_GCF`, `W_GCFD`, `W_GCFDP`, `W_GCFDPTn`. Interpret adjacent differences as **conditional effects**, not additive percentages. All W factors share the noinline clone boundary, so compare against W rather than B. `Tn` vs B and `W_Tn` vs W give telemetry sensitivity under two layouts.

No control removes existing call entry/frame creation/native gating/return GC logic in the runtime. Existing native return handling already chains through `bender_native_ret_pop_deferred`; naively adding another pop inside the executor would double-pop. This experiment therefore makes no direct estimate of intrinsic existing call/return boundary cost. Q deliberately increases dispatch frequency instead.

## Semantics argument and verification

G only enters the reduced-guard path when both initial parameters are numeric and within [-2,2], excluding NaNs and infinities. zi/zr/i initialize numerically. At continuing iterations the previous escape test bounds squared magnitude; bounded cr/ci keep intermediate arithmetic finite, and i increments remain numeric even for an infinite iteration limit. A nonnumeric captured limit still falls back at PC4 after the same preceding writes. Refused parameter gates execute the original executor from PC0. C validates and caches the real environment, preserving its first read and validation side effects; after any interrupt the untouched resume executor re-reads it. The direct test deliberately mutates captured limit from 50 to 3 inside a poll callback and witnesses original return 3 versus cached return 50, demonstrating why C is conditional rather than a general semantic optimization.

F retains boxed representations and uses the **real frame header**, not a header adjacent to the local array. `bender_env_valid` may mutate environment metadata but does not allocate; the real poll only reads interrupt/quantum state. No helper can collect or inspect arbitrary slot contents during the cached arithmetic region; real slots stay roots for preexisting boxed values. Every possible fast-path VM/interrupt return spills first. No cached state survives resume. Direct tests replace poll only in separate test executables and compare all 11 slots, result kind, resume PC, and poll counts against the untouched executor, including first/second/third-poll interruption. This does not prove safe for arbitrary allocating executor extensions or external debugger slot observation.

`verification.json` records linked fast-clone instruction listing lengths (not hot-loop instruction counts), poll/environment call sites and indirect branches. P's fast clone has zero poll calls; D's fast clone has zero indirect branches. Separate direct tests cover PC0 fast selection, numeric and invalid inputs, nonnumeric capture, invalid environment, and every arbitrary-PC resume 1..22. Separate N=200 startup-to-output instrumented builds count actual wrapper path selection: W has 40,000 PC0 fast entries and 4,779 arbitrary-PC resume entries; the fully combined W_GCFDPTn has 40,000 fast entries and zero resume entries. These probe binaries are never timed. Consequently, non-P controls are **partial interventions**: after a real interruption they resume in the untouched executor for the rest of that invocation, whereas P also changes the amount of execution covered by fast lowering. Do not attribute that interaction solely to the poll call instruction.

Every frozen binary passed byte-identical PBM output at N=8,16,24,32,64,200,512,1600 against the exact original; N=200 is additionally checked against the repository oracle. Original nonmultiples-of-eight (e.g. N=1) fail before rendering because the existing benchmark computes a fractional buffer capacity; we did not repair that algorithm or count unsupported sizes as passes. PBM parity establishes this workload result, not interrupt, mutation, debugging, or generic-language equivalence.
