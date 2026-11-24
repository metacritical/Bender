# TTFX Bender/SBCL matched study

AI-authored plan under user direction. The user proposed TTFX as the next
matched workload for bytecode/machine-code and GC/runtime comparison.

## Existing authoritative evidence

- The TTFX checkout's `bench/languages.md` publishes five cross-runtime effects:
  `wipe`, `highlight`, `expand`, `randomsequence`, and `scattered`.
- `bench/validate-languages.py` is the exact length-prefixed ANSI frame oracle
  over basic/paragraph/logo inputs and seeds 42/1337.
- `bench/validate-bender.py` is the 37-effect Bender regression oracle.
- The untracked `ML/ttfx/sbcl-port/` contains all 37 effects. Its own deterministic
  default golden suite currently passes 37/37, although that proves its Ruby-
  golden defaults rather than the complete shared Rust/Bender option matrix.

## Study sequence

1. Extend the shared-five exact-dump validator to the SBCL port before timing.
   Mismatch or unsupported options are exclusions, never timing observations.
2. Start with portable pure kernels:
   - xoshiro state transition/bounded draw/shuffle;
   - polynomial easing and easing-sequence transition;
   - a compact path/motion step;
   - batched active-character motion;
   - separately, in-memory ANSI frame assembly.
3. Freeze literal inputs and output exact state records/checksums. Run Bender
   AOT native and precompiled SBCL FASL, one warmup and at least 16 retained
   alternating ABBA/BAAB blocks, each observation scaled above 100 ms.
4. Record inner elapsed time, allocation bytes/objects, GC count/time, RSS,
   p05/p50/p95/p99/max, paired log ratio and whole-block bootstrap interval.
5. Save Bender bytecode, generated C, native manifests, linked symbol ranges
   and disassembly; save SBCL source/FASL hash, `disassemble` output and body
   ranges. Annotate representation, guards, roots, polls, calls and spills.
6. Confirm with the full shared-five effects after pure-kernel causes are known.
   Exclude GUI and terminal writes from the compute score.

## Native/GC requirements

Bender instrumentation must prove positive entries and ops for every timed
native kernel. Its normal boxed fiber frame remains the root oracle. Add effect
classification and publication counters before attempting root-map-based scan
reduction. SBCL 2.6.10 on this host is precise GENCGC without `:SB-SAFEPOINT`;
it uses segregated descriptor/non-descriptor registers and stacks, not a general
per-PC slot bitmap. Transfer the representation partition and auditable boundary
publication idea, not the page-fault safepoint implementation.

The first likely TTFX compiler target is locally typed, guarded loop residency
for RNG/easing/motion state: unboxed numeric locals, direct proven sequence
access, exact poll/deopt semantics, and materialization at effect/GC/observer
boundaries. Full-frame formatting remains a separate allocation/buffer target.
