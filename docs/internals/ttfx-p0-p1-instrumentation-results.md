# TTFX P0/P1 instrumentation results

AI-authored investigation under user direction; exploratory, not a performance claim. No runtime or TTFX repository files were edited. Scratch instrumentation is `tmp/ttfx-phase-e/p0-sbcl-instrumented.lisp` in this checkout; it is derived from the existing fixture and is not a repository benchmark edit.

## Location and state

`ML/ttfx` does not exist under this checkout (`janet/ML` contains `trinecraft`). The actual checkout is `/Users/pankajdoharey/Development/Projects/ML/ttfx`, HEAD `1280a96`. Its pre-existing worktree has modified `bench/languages.md`, `bench/validate-languages.py` and untracked `bench/bender-sbcl/`, `sbcl-port/`, and `ruby-port/HANDOFF-PROMPT.md`; these were not modified here. Bender checkout HEAD `f5c784c9f`, `build/bender` SHA-256 `a0e5563dc00a80fef4cd935a2267cca2398b91c157756440472f129d9b62f899`; SBCL 2.6.10.

## P0 audit

Existing `bench/bender-sbcl/p0-bender.ben` imports `janet-port/src/rng-kernels.ben` and runs `k-next-word!` over fixed little-endian limb arrays. `p0-sbcl.lisp` implements the same xoshiro256++ transition with integer words; its fixed initial state encodes those same limbs. Both checksum the first and last output bytes and print the last output, all four final state words, step count and checksum. The shared exact stdout oracle is unchanged. This tests transition only, not seed expansion, bounded draws, shuffle, or per-step intermediate equality. Zero steps is not a shared valid case: SBCL's `out` remains NIL. Agreement between two implementations is not an independent known-answer test.

Representations and incidental work differ: the Bender kernel updates preallocated byte arrays; SBCL's generic word arithmetic and `(bytes out)`/`last` in every checksum iteration allocate lists and likely bignums. Therefore neither allocation nor timings isolate RNG transition alone. Existing runner uses script execution and startup-inclusive wall time, five retained samples with fixed ordering, no AOT/FASL and no native entry proof. It sets `JANET_NO_PROFILE` only for correctness subprocesses, not timing (`run` omits the env argument). It ignores timed stdout. Thus its timings do not meet the study plan's matched performance protocol.

`python3 <ttfx>/bench/bender-sbcl/p0-run.py` passed exact output at 1024 steps, SHA-256 `edb98c6cc08b0a03f8469072c88b504a209c85d6fe569c88e9129e2804c92e2f`. This pass does not validate native execution.

## Scratch allocation experiment

The AI-authored scratch copy brackets only SBCL's loop with `sb-ext:get-bytes-consed` and `sb-ext:*gc-run-time*`, writing the deltas to stderr; original stdout remains byte-identical. At 10,000 steps it reported 7,928,640 bytes and 0 internal GC time units; `diff` against Bender passed, stdout SHA-256 `cea3e6ac839378f888ac28156fa2d0de4d92c21915dcc48bc1b2cbcc6ea5ac9c`. These counts include checksum machinery and SBCL's allocation accounting granularity, not just RNG or object counts; zero measured GC time is not proof no collection occurred.

At 100,000 steps five alternating-order pairs of fresh processes, with `BENDER_NO_PROFILE=1`, all exact stdout hashes matched `11dde34e3eece3d9cb8a797cf985477ba8794cee52207109df52eab98317290f`. Bender external wall ms: 220.994, 218.661, 221.142, 220.792, 225.970. Instrumented SBCL: 61.636, 55.891, 55.578, 55.171, 63.181. Each SBCL sample reported 79,352,560 bytes consed; GC runtime deltas 873–1107 microseconds (internal units per second 1,000,000). No GC count or Bender allocation measurement was obtained. These process timings include startup, compilation/loading and output, are not warmed AOT/FASL kernel timings, are too few for distributions, and have different representation and instrumentation; do not interpret their ratio as a runtime comparison.

Existing Bender `BENDER_ALLOC_COUNT` is a compile-time probe (`docs/internals/g0a-scratch.md`), not proven enabled in this binary; zero or missing counters cannot establish no allocations/GC. A comparable scoped census requires a separately built instrumented binary and explicit boundaries, baseline subtraction and verification of enabled counters, avoiding runtime source changes. Keep stdout oracle separate from diagnostics.

## P1 decision

Existing `janet-port/src/easing.ben` and `sbcl-port/src/easing.lisp` specify polynomial functions including `in_quad`, `out_quad`, `in_out_quad`, cubic, quartic and quintic. They do not specify a cross-runtime kernel workload, input sequence, operation/rounding order, sequence transition semantics, or output oracle. SBCL uses `dpow` through libm for several powers; replacing it with multiplies is not automatically equivalent. A matched P1 fixture was **not built**: arbitrarily choosing these missing details would create a new synthetic benchmark rather than faithfully port a specified one.

Recommended next step: agree on a P1 contract with exact sampled dyadic inputs including endpoints and 0.5 branches, named operation ordering and double/rounding policy, exact bit-pattern or justified tolerance oracle, and separate easing-sequence state/edge cases. Then establish an independent reference and confirm both outputs before precompiled measurements. For P0 add an independent known-answer vector, exclude/fix zero steps, split checksum overhead from transition while retaining state/output oracle, compile SBCL FASL and Bender AOT, prove native entries, and collect enough warm randomized blocks and scoped allocation/GC data.
