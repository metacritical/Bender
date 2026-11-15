# Future enhancement: ML-guided shape inference and specialization

*Status: deferred. Recorded for later reference at the project owner's
direction. Nothing here is implemented. This design note is AI-authored and
summarizes a discussion between the project owner and an AI agent; the idea of a
small, purpose-built model for unboxing came from the project owner.*

## The idea

Train a small, specialized model (well under 10 MB) whose only job is to help
Bender's compiler produce unboxed native code. It needs no world knowledge,
only program structure: infer value types and record shapes, and decide which
functions are worth specializing, inlining or unboxing. The interpreter and the
AOT compiler would consult it instead of relying only on hand-written
heuristics.

## Feasibility

- Learned type inference for dynamic languages is an established research area
  (DeepTyper, LambdaNet, TypeWriter, Type4Py for Python/JavaScript). Those
  models are small.
- Learned compiler policies ship in production compilers. Google's MLGO puts
  small trained models inside LLVM for inlining-for-size and register-allocation
  eviction decisions. The models are hundreds of kilobytes, compiled ahead of
  time into the compiler.
- A sub-10 MB model is therefore realistic. An accurate claim for Bender would
  be "a learned shape and specialization policy for a dynamic Lisp's
  ahead-of-time compiler", not "the first neural-network compiler".

## Where a model adds value, and where it does not

| Use | Value |
|---|---|
| Shapes in profiled hot code | Low. PGO already records the exact observed shapes, and static analysis proves some. A model cannot beat ground truth. |
| Shapes and types in unprofiled code (first runs, cold paths, new programs) | Real. The model predicts likely shapes and types where no profile exists. |
| Optimization decisions: what to clone, inline, unbox; code-size budget | Highest. This is where MLGO-style policies win, and it is the most heuristic-heavy part of the specialization tier. |

## Non-negotiable rules

1. **Suggestions only.** The model never decides correctness. Every
   specialization it proposes keeps an entry guard and the exact fallback to the
   boxed VM path. A wrong prediction may cost speed, never correctness.
2. **Build-time inference.** The model runs when compiling, not while the
   program runs. Native code stays ahead-of-time and signed, so it remains valid
   on iOS (no runtime code generation).
3. **Reproducible builds.** Pin the model weights and version into the build
   identity. Use deterministic CPU inference, so the same input always yields
   the same binary.
4. **Kill switch.** One flag disables the model and falls back to the heuristic
   policy.

## Prerequisites (must exist first)

The model sits on top of the specialization tier; it cannot replace it. Build,
in order (see the main native track in the standing plan):

- S0 design and baselines for `ctx-frame-string` and `ctx-path-step`
- S1 call-tree optimizer (call graph, inlining, monomorphic direct calls)
- S2 shape inference for record-shaped tables
- S3 fixed-offset field access with exact fallback
- S4 whole-function specialization with guarded deoptimization
- S5 unboxed locals through loops
- S6 allocation removal (scalar replacement, destination passing)

These give the model a menu of decisions, the guards that make wrong
predictions safe, and a strong heuristic baseline to beat.

## Training data

- **Labels are cheap.** PGO runs give exact type and shape ground truth
  automatically. Timing gates give speedup rewards for optimization decisions.
- **The corpus is the risk.** Bender code today is mostly the ttfx benchmark,
  the game and the test suites. Expand it, for example by porting Janet code or
  generating programs, before training.

## Alternative to training: weight-space programming

The project owner pointed to MIT CSAIL's "Sparks of Weight-Space Programming"
(Takehi, Teoh, Zhang, Khattab, November 2026,
https://rikiyat.github.io/blog/weight-space-programming/). It reports that a
frontier LLM can read and write neural-network weights directly, without
gradients: identifying what a network was trained for from raw weights, fixing
a failing control policy by editing 3.5% of its weights, writing game-playing
networks from scratch that beat PPO-trained ones, and repairing a reasoning
loop in Qwen3.5-0.8B by editing 0.016% of its weights (MATH-500 7.9% -> 48.1%).

This is a credible way to build the small policy model without a large
training corpus: have an LLM write or edit the network's weights from the
specification (shape/type prediction and specialization cost model), then
validate it on profiled ground truth. The authors present these as early
"sparks" on small networks and one small LLM, so treat it as an experiment.
It does not change the rules above: the model only suggests, every
specialization stays guarded, and it must beat the heuristic policy on the
frozen gates. It also does not replace S2 shape inference, which is exact and
verifiable as ordinary compiler code.

Order of attempts when this work starts: (1) weight-space-programmed policy
from the spec, (2) distillation from the S1-S4 heuristics, (3) conventional
training once the corpus is large enough. Keep whichever measures best.

## Acceptance gate

Treat the model like any other change. It merges only if it is correct (full
tests, native suites, byte parity), independently reviewed, and measurably
faster with a 95% CI above 0 **than the heuristic policy** on the frozen
benchmark gates, with no regression in any measured cell. Report model size,
inference time added to builds, and prediction accuracy against profiled ground
truth.

## Proposed placement

S8 in the main native track, after S0–S7 have landed and been measured.

## Related: learned dispatch tuning (offline only)

Discussed with the project owner, AI-authored summary. A model or a GPU in
the interpreter's dispatch loop does not pay: a GPU round trip (5-50 us) is
thousands of opcode dispatches (1-3 ns each), and software cannot act on a
prediction early because the real next opcode is one load away. The CPU's
own branch predictor is the right predictor; the VM's job is to give it
well-shaped branches (threaded or tail-call dispatch, FE-3 in the plan).

Where learning does help is offline, at build time: mine many PGO profiles
to choose which opcode sequences to fuse into superinstructions, which
generic opcodes to quicken into type-specialized ones, and the order of hot
handlers in the hot text section (FE-4 / FE-5). Same rules as above: the
choices only shape generated code, every specialization stays guarded, and
the result must beat the heuristic choice on the frozen gates.
