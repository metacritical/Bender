# Bounded opt-in PC0 executor entry

AI-authored implementation under user direction. `BENDER_NATIVE_PC0_ENTRY=1` is an **emission-time experimental opt-in**, not a new default. No runtime ABI, interpreter, bytecode, arithmetic, telemetry, captured-binding read, poll, slot storage, return, GC or fallback rule is changed.

## Shape

`tools/native-pc0-entry.ben` accepts at most 128 instructions and 32 slots, an explicit nonallocating arithmetic/control/primitive-load/capture-load opcode allowlist, and an unconditional backward edge. The existing caller already requires ordinary nonvariadic loop definitions without nested definitions or exposed local environments. Existing specialized sum/numeric/tuple/scalar loop lowerings are excluded. Calls, allocation, collection access, mutations and unknown opcodes refuse. Cutoffs were selected before measurements and were not adjusted to obtain an improvement.

The emitter records exact C text boundaries and creates two `noinline` function bodies:

- PC0 clone: exact prologue and bytecode lowering body, replacing only entry switch with `goto L0`.
- Generic-resume clone: exact original function body, including arbitrary-PC switch.

The descriptor wrapper compares `*pc == d->bytecode` and selects PC0 or generic. Both clones share the same original counters, descriptors, frame slots and helpers. No cached local state crosses an exit. Hooks `BENDER_NATIVE_PC0_HOOK()` and `BENDER_NATIVE_RESUME_HOOK()` exist only when supplied by separate diagnostic probe builds. The noinline attribute avoids reintroducing the switch via optimizer merging and makes activation auditable, but function layout/code growth and wrapper boundary are part of this intervention.

Default unset/0 does not load the new module. New module definitions use no gensym-producing load-time macros. An independent same-process HEAD/current emitter witness produced byte-identical default C; `test-callgraph-golden` remains the broader gate.

## Numeric-guard arm: not implemented

The separate guard-elimination arm is a **no-go for this generic bounded eligibility class**, not silently merged into PC0. The entry split alone proves only the incoming PC and code identity. It does not prove numeric or finite parameter values, loop-carried ranges, or number-tag preservation after NaN-producing arithmetic under the configured boxing layout. Runtime `bender_checktype` accepts some numeric NaNs, whereas arbitrary NaN payloads can share tagged encodings; proving only `:number` is not a finite/range or NaN-payload result proof. Inf-Inf and 0*Inf demonstrate reachable NaN-producing arithmetic even from number-tagged inputs.

More importantly, `ldu` reads potentially mutable **live** bindings on every executed visit. Hoisting a guard or capture check across a poll needs a no-mutation proof; the preexisting diagnostic C-cache witness showed return3 versus cached50 when capture changed during a poll. Removing per-op guards from source hints or from PC0 eligibility would therefore assume missing obligations. Existing typed/range verified region lowerings have separate restricted contracts; this change deliberately excludes rather than weakens them. A future guard arm needs a verified per-CFG-edge finite/value result proof plus exact pre-effect deopt/PC/materialization and capture invalidation rules. We do not emit a fake arm with ignored selection or special-case Mandelbrot's source shape.

## Verification

`make NATIVE_EXECUTORS=1 test-native-pc0-entry` generates ordinary source definitions with/without split, refuses an effectful loop, then compares independent generic/split descriptors at PC0 and every arbitrary-PC entry. Comparisons cover every 32-slot backing element, result kind, PC, poll count and six telemetry deltas; input cases include nil, NaN, infinity, signed zero, nonnumeric capture, invalid environment, and capture mutation during poll. One-shot first/second/third-poll interruptions prevent synthetic interior states from running indefinitely. Matrix covers normal boxing, no-NaN-box representation, interpreter-interrupt-disabled compilation, and ASan/UBSan.

Two measured workloads will use unchanged existing sources: benchmarksgame Mandelbrot and `bench/cross-runtime/num-kernel.ben`. The latter is a separate committed checksum workload (commit `5e403125`) but also an orbit loop; it is **not evidence across algorithm families**. Spectralnorm and nbody hot loops fail the deliberately narrow effects allowlist. We do not broaden eligibility merely for a second attractive measurement.
