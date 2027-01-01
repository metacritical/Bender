# Signed bitwise values across closed calls

This Phase 1 extension, its regression suite and this note are AI-authored
by OpenAI GPT-6.3 Astra. All public defaults are unchanged.

`BENDER_WPO_GLOBAL_I32=1` lets `early-global-storage/solve-guarded-region`
consider `band`, `bor` and `bxor` in a multi-function region. The only
external entry checks its numeric arguments. Every private target must be
a capture-free lexical child, and all calls must be accounted for. For
example, the standalone machine tail path can use:

```bender
(fn [x y]
  (let [step (fn [a b] (bxor (band (+ a 1) 255) (bor b 4)))]
    (step x y)))
```

Set `BENDER_WPO_MACHINE_TAIL=1`, `BENDER_WPO_MACHINE_GLOBAL_CALL=1`,
`BENDER_WPO_GLOBAL_I32=1` and `BENDER_WPO_MACHINE_I32=1` for this example.
The original bytecode and closure checks still apply. The private `step`
accepts two `int32_t` arguments and writes an `int32_t` result. The root
widens that result exactly to binary64. The public entry retains boxed
arguments and the original VM fallback.

## Proof and refusal

1. `early-global-storage-proof.ben` already proves the **normal return**
   of a bitwise operation numeric when both inputs are numbers. Numeric
   operands can still throw. The guarded storage cut now prices both operands
   and the result as numbers, retaining the original effect audit.
2. `early-global-i32.ben` requires two grounded signed inputs and connects
   both to the result. Every incoming call, return, forward and phi arm
   must agree on width, including unexecuted arms. A fractional literal,
   negative zero, out-of-range literal or unsupported use blocks the whole
   connected component. A mask alone cannot establish a signed input.
3. `early-private-abi.ben` requires all three signed claims at each bitwise
   site. The machine graph retains the binary64 layout for validation.
   `early-machine-i32.ben` independently checks the graph, guards, overflow
   sites and private call edges. Only the multi-body C emitter opts into
   these bitwise instructions. If either switch is off or a width claim
   fails, the emitter refuses the bitwise region before publishing C.
4. On entry `nx_i32_arg` rejects nonintegral, nonfinite, out-of-range
   values and negative zero. Signed `&`, `|` and `^` stay in range.
   Addition and subtraction retain their signed overflow and FP checks.
   A miss discards pending polls and restarts the VM at PC 0 with the
   original boxed arguments. For example, `x = 2147483647` in the example
   overflows the addition; the VM reports the original `band` range error.

This extension leaves shifts, ordinary inlining, single-body machine
admission, physical backends and the separate linked AOT forwarding
planner unchanged. It makes no performance claim.

## Regression checks

Run from the repository root with a matching build. The suite sets and
restores the four switches. The linked checks require a native-enabled
host, its build headers, `ev/timeslice` and a system C compiler.

```sh
BENDER_NO_PROFILE=1 ./build/bender --no-jit test/suite-wpo-bitwise-i32.ben
BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD=./build BENDER_MACHINE_EXPECT_LIVE=1 \
  ./build/bender --no-jit test/suite-wpo-bitwise-i32.ben
BENDER_NO_PROFILE=1 BENDER_MACHINE_BUILD=./build BENDER_MACHINE_EXPECT_LIVE=0 \
  BENDER_NATIVE_FORCE_DEOPT=1 ./build/bender --no-jit test/suite-wpo-bitwise-i32.ben
```

The portable checks cover repeated calls, stale machine and width claims,
mixed arguments and unsupported operations. The linked checks compare
signed boundary results and VM errors, and verify one dispatch of an
overloaded `bor` operand on fallback.
