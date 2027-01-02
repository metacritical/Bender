# Targeting Bender: experimental numeric v1

This source-tree prototype exercises the [retargetable VM roadmap](../../docs/internals/wpo-future-expansions.md).
The three example grammars target the same words without generating Bender
source. The existing VM executes them. This AI-authored prototype requires
a build with the assembler enabled and supplies no new runtime opcodes.

From the checkout root, run `build/bender` and try:

```clojure
(import ./tools/frontend/numeric :as target)
(import ./tools/frontend/examples :as examples)
(def p (examples/scheme '(lambda (x) (+ (* x x) 1))))
(def q (examples/ml "fn x : real => x * x + 1"))
(print (deep= p q))                 # true
(def square-plus-one (target/load-function p))
(print (square-plus-one 7))         # 50
```

## Phase 17: a versioned subset

The interchange value is an immutable tuple `[:bender-numeric 1 arity words]`.
`words` is a tuple of unsigned 32-bit integers in execution order. This
specifies values in memory, with no file byte order or serialized VM pointers.
Version 1 accepts exactly these encodings, with the opcode in the low byte:

| Opcode | Mnemonic | Other bytes, low to high | Effect |
|---:|---|---|---|
| 43 | `ldi` | destination, low immediate, high immediate | Load a signed two's-complement 16-bit integer as a number |
| 6 | `add` | destination, left, right | Add two previously defined numbers |
| 8 | `sub` | destination, left, right | Subtract right from left |
| 10 | `mul` | destination, left, right | Multiply left and right |
| 3 | `ret` | result, zero, zero | Return the named slot |

Parameters occupy slots `0..arity-1`, with arity 0 through 255.
Instruction `i` (zero based) defines slot `arity+i`, at most 255.
Only the final instruction returns; it reads an existing slot and defines
none. A program has 1 through `257-arity` words. For the example above,
the independent producer fixture is `[:bender-numeric 1 1 [266 66091 33620742 771]]`.
The loader rejects unknown versions, bad words, invalid reads and extra
operations. It reconstructs assembly, invokes the VM assembler and verifier,
then checks every re-encoded word before exposing the function.

### Binary interchange for external producers

`wire/encode` and `wire/decode` provide an experimental file format.
Write ASCII `BNUM`, version byte `01`, an unsigned arity byte, then a
little-endian 16-bit word count and that many little-endian 32-bit words.
The count includes the return. The decoder accepts exactly one frame
(12–1,036 bytes), checks it against the numeric contract and verifies
that the VM assembler reproduces the words. Use a trusted producer.

```clojure
(import ./tools/frontend/wire :as wire)
(import ./tools/frontend/ruby :as ruby)
(def encoded (wire/encode (ruby/compile-lambda "->(x) { x*x + 1 }")))
(print (= encoded (wire/encode p))) ; true
(print ((target/load-function (wire/decode encoded)) 7)) ; 50
```

The Ruby-style example accepts lowercase ASCII names, parentheses,
nonnegative decimal integer literals up to 32767 and binary `+`, `-`,
`*` with conventional precedence. Its limit is 4096 bytes and 64 levels
of parenthesis nesting. It uses the same numeric rules as the other
examples. Ruby object dispatch, integer promotion and blocks remain open.
AI-authored by OpenAI GPT-6.3 Astra.

## Phases 18–20: builder and calls

```clojure
(def b (target/builder 1))
(def squared (target/emit b :mul 0 0))
(def one (target/emit b :literal 1))
(def result (target/emit b :add squared one))
(def artifact (target/finish b result))
(print (deep= artifact p))          # true
```

Each producer owns its mutable builder. `finish` takes an immutable snapshot.
`load-function` returns a checked callable with numeric arguments and a
single numeric result. Compose functions by passing that result to another
callable. Arithmetic uses VM binary64 semantics. Parameters retain signed
zero. The integer literal format has only one zero; the builder rejects a
negative-zero numeric literal. No implicit coercions or user methods.

## Phases 21–22: examples and conformance

`scheme` takes a lambda datum with unique symbol parameters, integer literals
and binary prefix `+`, `-`, `*` expressions up to depth 64. `ml` takes a
space-separated string up to 4096 bytes with one lowercase parameter,
the annotation `real`, decimal integer literals and left-associative
infix operators. Multiplication binds more tightly than addition and
subtraction. The integer token `-0` denotes zero. These grammars demonstrate
lowering; neither implements the full language.

```sh
make -j6 all
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-frontend-numeric.ben
BENDER_NO_PROFILE=1 build/bender test/suite-frontend-numeric.ben
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-frontend-wire.ben
```

The suite checks fixed words, malformed inputs, frame limits and 128
generated expression pairs against independent arithmetic. It also runs
under `make test`. These checks do not qualify untrusted code or establish
JIT entry. Remaining work includes the other 85 mnemonics, a public CFG
and SSA builder, object and binding semantics, cross-language calls inside
bytecode, closures, source maps, exception and suspension edges, native
recovery, sustained fuzzing and multi-platform conformance.
