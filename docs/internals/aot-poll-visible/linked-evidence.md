# Linked same-poll visibility evidence

AI-authored uninstrumented linked-code inspection, not timing. Frozen cohort `/tmp/poll-visible-h9rpz5rt`; `manifest.json` contains hashes, full disassembly, source/settings, final link commands and separate measured-size activation probes. Derived function listings live beside frozen binaries (`nx_<id>_pc0.asm`).

## Target correspondence

Prior sampled helper `_bender_native_poll` at `0x1000a9e8c..0x1000a9edc` performs condition guard, TLS resolver indirect call, relaxed auto_suspend load, quantum read/decrement and return. The changed code targets that **same decision**, not generic interpreter dispatch or all TLS costs. Current optional accessor acquires pointers once per invocation; calling/effectful executors are unchanged.

## PBM resident supported hot branch

Visible uninstrumented `_nx_1_pc0`:

- Full computed boxed frame stores `0x100001dec..0x100001e04` precede the poll's descriptor-null check at`...e08` and actual auto_suspend word load at`...e14`.
- auto_suspend true returns interrupt without quantum decrement. False reaches quantum word load`...e28`; zero skips remaining.
- Remaining load/subtract/store at`...e34..e3c`, signed compare/cset`...e40..e44`, then join interrupt decision. Exactly one decrement, same original condition argument1 and backedge/exit semantics.
- Null pointer takes cold original-helper path at`0x100001cbc..0x100001cd8`, including `_bender_native_poll` call`...cc8`. Static helper call sites therefore remain; this is deliberate runtime compatibility fallback, not active repeated TLS lookup on a supported view.
- The full clone also retains generic arithmetic fallback. Listing length737 is not a hot-loop instruction count, and explicit pointer loads/compiler barriers can add other work. Callee-saved/register allocation/layout differ from control.

No FMA/FP flags were changed. Compiler barriers remain in generated semantics even though empty barriers have no machine opcode; the actual stores-before-load addresses confirm the frozen linked ordering.

## Independent reduction

Existing source `test/fixtures/native-scalar-loop.ben` provides branch-weighted/extra/copy/root functions; scalar specializer disabled. A generated driver repeats branch-weighted without modifying its algorithm. Separate probes at measured1,000,000 iterations x32 report37PC0 entries and160,804 arbitrary resumes, identical control/visible. All four eligible loop clones contain one per-invocation view call; supported poll decisions are inline, cold fallback helper retained. The long-loop ordinary resume path is material here, not merely an unused PC0 declaration. Output includes the fixture's original initialization assertion/print identically in both compiled and interpreter oracles.

## Additional gates / limitations

- No-NaN-box and portable-dispatch core drift/thread/reinit tests passed167enumerated cases each: `/tmp/poll-visible-alt-a8iH4PTJ/{nonnanbox,portable}.log`.
- Attempted full runtime C11 stdatomic backend cannot compile due existing capi.c use of plain volatile int pointers with `_Atomic` APIs; detailed errors retained`.../stdatomic-build.log`. No equivalence claim on that unavailable runtime configuration. Unsupported-client fallback is tested.
- `ripwire_edit_check` at`dc40c016c+dirty` identifies new accessor,4direct callers,no arity incompatibility. Test gate names both new direct harnesses and their shell suite, but broad old generated-code/name-resolution blast radius remains unmodeled/noisy; full generic merge-safety is not asserted. Actual direct tests/default golden/full native regression evidence is in README.

All executable work stopped before handoff to independent timing. No measured speedup is claimed by this implementation evidence.
