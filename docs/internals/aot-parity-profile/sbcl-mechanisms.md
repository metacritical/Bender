# SBCL compiler mechanisms relevant to Bender

AI-authored source/evidence inventory under user direction. Read-only inspection only; no compilation, benchmark, profiling, source installation, or production change was performed for this note.

## Version and source availability

The installed SBCL is version 2.6.10 (`/opt/homebrew/Cellar/sbcl/2.6.10`); the version-matched source tree is **not locally present**. No upstream source file was fetched or read for this note. The links below are path references into the official `sbcl-2.6.10` tag, not source-verified line citations; verify tag/path availability before relying on them. The assembly excerpts cited below were read locally and are linked artifact evidence, not compiler source.

Official source locations (tag links):
- [ARM64 backend](https://github.com/sbcl/sbcl/tree/sbcl-2.6.10/src/compiler/arm64), especially `float.lisp`, `call.lisp`, `vm.lisp`, and `parms.lisp`.
- [Type/representation and IR2 machinery](https://github.com/sbcl/sbcl/tree/sbcl-2.6.10/src/compiler), with `represent.lisp`, `generic/`, and `main.lisp` as orientation points.
- [Policy/known-function declarations](https://github.com/sbcl/sbcl/tree/sbcl-2.6.10/src/compiler), including compiler transforms and `knownfun.lisp` where present; exact names and line numbers are tag-dependent.
- [Runtime safepoint/GC support](https://github.com/sbcl/sbcl/tree/sbcl-2.6.10/src/runtime), especially `arm64-assem.S`, `gc-common.c`, and `interrupt.c` (paths may vary by tag).

## Mechanisms and what the timed caller demonstrates

Primary assembly example is the timed inline arm's `GAME-MAIN`, not the separate `study-mandel` component. Its `L11` loop at `docs/internals/mandel-residency-audit/inline.asm:251–268` performs the iterative double arithmetic in D0–D4 and branches back from `0x62c` to `L11` at `0x5ec`; the hot backedge itself shows no call or explicit poll. This is evidence about that emitted loop only.

- **Unboxed double representation.** In the inline caller, FP operations and intermediates are in D registers within `0x5ec–0x620`. The loop also loads a double from `[NFP]` at `0x5fc`; this excerpt alone does not establish every value's entry representation or boundary boxing. In the noninline control, `noninline.asm:251–269` visibly stores scalar/frame state and enters allocation/pseudo-atomic machinery; see `noninline.asm:245–267`. Do not confuse the comparison with proof that all SBCL double values are unboxed.
- **Known calls / inlining.** Manual: [inline expansion](https://www.sbcl.org/manual/index.html#Inline-Expansion), [local call](https://www.sbcl.org/manual/index.html#local-call), [block compilation](https://www.sbcl.org/manual/index.html#block-compilation). The checked-in `inline.lisp` and `noninline.lisp` are the experiment inputs; the report says inline is secondary and primary noninline output retains `FDEFN MANDEL-ITER` loads/indirect calls. Direct linked evidence: `noninline.asm:284–290` loads `FDEFN MANDEL-ITER` and `BLR LR`; the inline timed `GAME-MAIN` contains the loop body at `0x5ec–0x62c`. This establishes the paired inline/noninline arrangement for these artifacts, not a universal inlining rule.
- **ARM64 calling convention.** The visible inline loop uses FP registers D0–D4 and integer registers for counters/control (`inline.asm:251–268`). Noninline control's call sequence loads function definition, sets NARGS, establishes CFP, and branches indirectly (`noninline.asm:284–290`). These linked excerpts establish the emitted choices in these callers, not a complete or private raw-double ABI contract. Backend file names listed above are uninspected source references.
- **Safepoints/polls.** The inline hot backedge at `0x62c -> 0x5ec` contains only the conditional branch; the surrounding caller includes other calls. Noninline path has a call boundary and interrupt-related pseudo-atomic sequence (`noninline.asm:254–289`). The excerpt does not prove global absence/presence policy for GC safepoints; the runtime source links are uninspected paths only. Bender must retain its documented polls/materialization unless its own semantics and proof authorize a change.

## Architecture options for Bender (not implementation directives)

1. Keep the current verified scalar loop design: checked/dynamic public entry, proved native scalar state, explicit materialization at exits and effectful boundaries. SBCL's checked-entry/unboxed-body sequence is a useful analogue.
2. For exact-identity, proven nonallocating native callees only, consider private typed leaf entries plus checked wrappers. Preserve generic call, poll, frame/debug/profile identity, GC roots, and fallback for allocating/callback/frame-moving calls. The linked Mandel caller does not demonstrate this ABI.
3. Investigate proof-driven elimination of selected redundant finite/range checks while retaining polls and all observable state. SBCL's no-poll loop is not a license to remove Bender polls; proofs must include resumed/header states and exact numeric semantics.
4. Treat local-call/inlining as separate optimization choices requiring Bender's dynamic redefinition/identity/trace semantics to be preserved. No conclusion that call boundaries explain this particular loop gap follows from the call-free witness.

## Linked evidence pointers

- `docs/internals/bender-sbcl-study-evidence/sbcl-code/sbcl-code-manifest.jsonl`: retained component sizes/body offsets.
- Read locally: `docs/internals/mandel-residency-audit/inline.asm:251–268`, `noninline.asm:245–290`, and `report.md:7,40–45`; the timed example is inline `GAME-MAIN`, with report identifying noninline `MANDEL-ITER` indirect calls.
- Read locally as prior synthesized context: `docs/internals/sbcl-unboxing-lessons.md`; its `study-mandel` disassembly references are not the primary assembly example for this note.
- Read locally: `docs/internals/aot-parity-profile/protocol.md`. Other profile files are pointers only; no profiling was performed for this note.
- Official SBCL source links above are uninspected path references because source is not locally present; no source-level mechanism claim here should be mistaken for a verified 2.6.10 code citation. General SBCL features are distinguished from what these two caller artifacts actually show.
