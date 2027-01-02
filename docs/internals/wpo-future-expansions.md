# Future expansions after Phase 16

Work has started with the [numeric v1 experiment](../../tools/frontend/README.md).
It exercises one small part of each phase: five instruction encodings,
a straight-line builder, numeric calls, three source grammars, a portable
binary frame and differential tests. General language support and a stable
ABI remain open. The following
sections preserve the historical AI-authored roadmap recommendation verbatim.

## 6. My recommendation for the roadmap

I would preserve our current roadmap and introduce a subsequent initiative.

| Phase | Objective |
|---|---|
| 9 | Incremental compilation — current |
| 10 | Closed-world compilation |
| 11–16 | Progressive typed SSA and shared compiler infrastructure |
| **17** | Formal bytecode specification and compatibility |
| **18** | Public language-neutral IR and builder APIs |
| **19** | Common runtime types and interoperability |
| **20** | Frontend development SDK |
| **21** | Independent reference language implementations |
| **22** | Verification, fuzzing and production qualification |

For Phase 21, I would choose two deliberately different reference languages:

1. **A small Scheme implementation** — exercises closures, recursion, lexical scoping and dynamic specialization.
2. **A small statically typed ML-like language** — exercises typed SSA, algebraic data types, unboxing and native compilation.

Neither should need to generate Bender source code as an intermediate step.

## 7. One architectural decision worth making now

Even though multi-language support would come later, **we should design the progressive typed SSA infrastructure in Phases 11–16 with language neutrality in mind from the beginning.**

Keep these concerns separated:

```text
Bender language semantics
           │
           ▼
Language-neutral compiler IR
           │
           ▼
Optimization infrastructure
           │
           ▼
Bender VM and native runtime
```

Retrofitting that separation after the optimizer becomes deeply coupled to Bender-specific syntax would be considerably more expensive.

My assessment is that **Bender is already capable enough to experiment with an external language frontend today**. After the current WPO and typed SSA roadmap, it could become a serious candidate for a general-purpose managed language compilation platform.

I would pursue that possibility while preserving Bender's lightweight runtime and portable-C philosophy.

---

## Additional Phase 21 candidates: Ruby, JavaScript and Python

AI-authored feasibility notes requested by the user, separate from the
verbatim proposal. These are hypotheses to test, not compatibility claims.
The user's managed C goal also remains open: retain safety guarantees,
eliminate checks only with proofs or guarded recovery, and compare matching
workloads with optimized C before claiming parity.

An experimental frontend could lower parsed source to the assembly accepted
by `bender_asm` and run verified bytecode. Start with trusted source. Use a
language-specific runtime for semantics the VM does not directly provide.
Check that each frontend preserves source positions, exception behavior and
GC roots before testing native acceleration. The existing Bender source
analysis pipeline may need adapters for foreign definitions and metadata.

| Language | First executable experiment | Harder compatibility tests |
|---|---|---|
| Ruby | Methods, blocks and `Enumerable`-style iteration | Reopen a class after warming a call site; check singleton methods, `method_missing`, block `return`, `break` and `ensure` against CRuby and RubySpec. |
| JavaScript | Standalone functions, closures, arrays and ordinary objects | Change a prototype after specialization; check getters, `this`, `undefined` versus `null`, sparse arrays, coercion, signed zero and promise jobs against Test262. Browser APIs and Node.js are separate host layers. |
| Python | Functions, lists, dictionaries, comprehensions and exceptions | Compare arbitrary-precision arithmetic, descriptors, method resolution order, generators and `finally` with a pinned CPython release and relevant standard-library tests. Native wheels need a separate extension strategy. |

For each experiment, pin the language version and publish the supported
subset. Run identical examples on the reference implementation and Bender's
VM, then compare native and forced-fallback paths. Include observable side
effects and exceptions. Record unsupported tests separately. A frontend
that accepts source does not imply compatibility with YARV, V8 or CPython
bytecode, their native extension APIs, or their package ecosystems.
