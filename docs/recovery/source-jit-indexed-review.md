# Indexed source-JIT review gate

AI-authored independent review, requested by the user before merging
`perf/source-jit-indexed-reduction` at `5801c6b68783e59b3337522aa409d0dfd23cf66b`.
The reviewed base is `590193fc0566608bf85baf5f7e9dfcf99a0bbbbd`. This
The initial review held it pending targeted tests and a divide-mode guard.
The AI-authored follow-up through `c7c15beec` adds both; independent
re-review approved it without a remaining production correctness blocker.

1. **Asynchronous interruption and reentry: test gap, not a proven defect.** In
   `src/include/bender-jit-indexed.h` on the pilot branch, a bounded
   reservation is checked before `p->run`, but the emitted chunk can run
   up to 128 iterations without resampling an interrupt. An interrupt
   arriving after the check can be delivered at a later VM boundary with
   different frame values, pending arguments, and saved PC from a
   per-call VM poll. The reviewer's initial claim that this violated the
   contract was **withdrawn**: the AOT strip contract permits observing an
   asynchronous interrupt at the next native reservation boundary
   (`docs/internals/quantum-automatic.md`), and the pilot documents the
   same rule. The original quantum regression compared completed values,
   not that interleaving. The follow-up adds a deterministic reservation
   boundary witness described below.
2. **Runtime divide mode.** The pilot checks the launcher's compile-time
   `BENDER_NATIVE_DIVIDE_AVAILABLE` at admission. A separately compiled
   AOT launcher and runtime may disagree when the runtime is built with
   `BENDER_NATIVE_DIVIDE_SHARED=1`. No existing public capability reliably
   identifies the linked VM's mode. The follow-up checks the runtime's
   compilation mode in `bender_auto_jit_callee_ok`. A separately compiled
   launcher/runtime witness covers both native-executor modes and detects a
   guard-removed mutant. It is not an end-to-end mixed AOT image test.
   The review identified a possible guard mismatch, not a demonstrated
   floating-point result difference.

No pilot functional tests were run as part of the initial independent review;
the reviewer inspected committed source without changing the active checkout.
The AI-authored follow-up adds a test-only one-shot hook before reservation,
between the cold path's reservation checks, and after reservation before
the emitted chunk. A C witness checks interruption PC, pending arguments,
exact frame bits, quantum debits, resumption after a parked array mutation
and GC, and the final result against a VM-only run. The last injection
models a request pending during the chunk; it does not claim to interrupt
an arbitrary machine instruction. The test asserts both native-executor
compile modes, checks that more than the default 200 polls remain after
requesting a 10,000-poll inherited budget, and checks that a plan
published just before a stage-2 interruption subsequently runs. The focused gate is:

```sh
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-indexed </dev/null
```

The independent reviewer reran the separate-object guard and mutant and
approved the corrected test-only follow-up; the test proves an inherited
budget above 200, not its exact initial value. Arbitrary cross-thread
interrupt timing and a complete mixed AOT image remain untested.

AI-run integrated candidate gates passed on macOS ARM64:

- `make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 TEST_JOBS=6 test </dev/null`
  both normally and with `BENDER_JIT_LOOPS=1 BENDER_JIT_INDEXED=1`.
- The latter full suite again with `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
  BENDER_GC_VERIFY_OLD_HOLDERS=1`.
- `make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-indexed
  </dev/null`, including the six corrected boundary witnesses.
- `make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-callgraph-golden
  CALLGRAPH_GOLDEN_BASE=909848572 </dev/null`: **542 byte-identical cases**.
- `make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-install-aot </dev/null`.

The original full/golden/install gates ran on `5cc77cc04`; `c7c15beec`
changed tests and this documentation only, and the opt-in and verified
full suites ran at that later commit. Raw qualification logs are retained
under `~/Bender-Recovery/2026-12-18/indexed-qualification-c7c15beec/`.
The earlier pilot qualification and local measurements are preserved in
`docs/recovery/source-jit-indexed.md` and
`~/Bender-Recovery/2026-12-17/source-jit-indexed-5801c6b68/`.
