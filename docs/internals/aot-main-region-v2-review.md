# Review: main-region v2 (native `div` + direct allowlisted C call)

AI-authored independent read-only review of `docs/internals/aot-main-region-v2-design.md`, done at user direction. No build, test, timing or code edit was performed. All line references are to the tree at `eea9ffeb`.

**Verdict: CLEAR-WITH-CONDITIONS.** The core semantics of the design are sound. Native division matches `vm_binop`. The direct C call can match the JOP_CALL C-function arm. Leaving errors to the existing longjmp leaves exactly the interpreter's post-error state. None of the conditions below is a correctness blocker for the stated mechanism. Conditions 2 and 3 must be met before any measurement is attributed.

## Verified points

1. **Division.** `_vm_binop` (`src/core/vm.c:873-890`) reads both operands, checks both NUMBER tags and then stores `bender_wrap_number(x1 / x2)` with no poll, collection or zero guard. `vm_binop_immediate` (`vm.c:812-827`) does `x1 / CS`, where `CS` is the sign-extended top byte (`vm.c:73`). That is an exact int-to-double conversion. `JOP_DIVIDE_NUM` uses the same template (`vm.c:2786-2787`). The non-number paths commit PC K before `bender_binop_call` / `bender_mcall`, so an effect-free native exit at K is exact. In a NaN-box build, `bender_wrap_number` is a union store (`wrap.c:225-229`). The generated TU mirrors it inline as `nx_nanbox_from_double` (`tools/loop-executor.ben:85,103`), which is bit-identical. Strict FP is already enforced in the generated TU: `#error` on `__FAST_MATH__` plus `FP_CONTRACT OFF` (`loop-executor.ben:470-471`).
2. **C-call arm.** In the VM, the order is: overflow check-and-clear+panic (`vm.c:3150`), then the poll (`3151`), then the callee load (`3152`), then the maxstack throw (`3154-3156`). In the C arm, the VM does commit, argc, cframe, call with `data+frame`, popframe, reacquire, store A, then `maybe_collect`, then `pc++` (`3234-3242`). The design refuses before the poll on overflow or maxstack, and the VM then repeats the whole check order. That keeps the error and poll order exact. `bender_native_alias_call` (`vm.c:565-571`) is the same commit/cframe/call/pop sequence.
3. **Errors.** `bender_signalv` (`capi.c:70-92`) longjmps to the innermost `bender_try`, which is the fiber trampoline's (`vm.c:3953-3984`) or a nested pcall. The frames abandoned are the trampoline, the executor and the helper. They hold only plain locals and `BenderNativePrivateContext`, which by contract holds numbers only (`include/bender-native-private.h:44-51`). `bender_try_init`/`bender_restore` save and restore `gc_suspend` (`vm.c:3821,3833`). At the target, the state is the same as the interpreter's: the main frame has pc=K, the top frame is a cframe (func NULL, pc=cfun), args are in place, and partial buffer writes stay. The post-trampoline code in `vm_native` (`vm.c:432-447`) is skipped, but nothing there is needed after an error. On resume, `run_vm` (`vm.c:2684-2704`) pops the cframe and skips the CALL.
4. **GC.** `cfun_buffer_u8` (`buffer.c:273-283`), `push_u8` (`156-159`) and `extra` (`118-134`) do not collect. `bender_gcpressure` only adds a count (`gc.c:107-109`), and no allocator path calls a collector. GC does not resize fiber stacks. Only `bender_fiber_cframe` can realloc `fiber->data` (`fiber.c:1129-1130`).
5. **Re-gate after GC.** A native exit at K+1 goes through `ret_pop_deferred`, which refuses for a non-RET word (`native_return.c:37-55`). `vm_native` then dispatches K+1 with no extra poll or GC.

## Conditions

1. **Division.** Reuse or factor the existing S4b division emitter (`tools/loop-executor.ben:852-862`, gated by `bender_native_s4 & 4`) so there is one native-division source, with one bit-parity test for both. Run the bit-parity test with the inline NaN-box mirror and with `-DBENDER_NATIVE_NO_INLINE_NANBOX`. List `divf` (`JOP_DIVIDE_FLOOR`, `asm.c:92`), `mod` and `rem` explicitly as remaining boundaries.
2. **Epoch policy.** `bender_native_alias_after_call` bumps `native_epoch` unconditionally (`vm.c:611-614`). Reusing it on every append forces a full `native_structure_matches` of main at the re-gate (`native_registry.c:161-175`). It also forces one of the callee at the next known call (`native_known_call.c:50-52,70-71`). That is about 640k full compares per N1600 image, which costs performance and confounds attribution. The existing native continuations run `maybe_collect` without a bump and keep running natively (`vm.c:698-700`, `vm.c:760-762`). Pick one policy and state it. Either match that convention, with no bump for an allowlisted cfun plus collection, or bump only when a collection actually ran. Count revalidations in the probe either way.
3. **Exit attribution counters.** Today's counters cannot separate the exit classes:
   - `native_vm_exits` and `native_exit_opcodes` count trampoline budget exhaustion (`vm.c:768-771`) together with executor boundary exits.
   - The budget hook is a no-op by default (`vm.c:44`).
   - INTERRUPT returns are not counted (`vm.c:443-446`).
   - The per-descriptor `_vmexits` count both outside-interior row exits (`tools/native-main-region.ben:67`) and interior VM-owned operations (`:73`) through the same `NX_BOUNDARY`.

   Add reason-coded counters for:
   - interior operation-boundary exits
   - outside-region/row exits
   - budget exhaustion, as a real runtime counter
   - call-poll interrupts
   - backedge-poll interrupts
   - refusal-before-poll, by reason
   - post-GC re-gate fallback at K+1

   Also state the prediction: each pixel spends 2 budget units (FRAME down plus ret_pop up, `vm.c:752-768`), so expect about 2.56M/32 = 80,000 budget exits per N1600 image. Separately, 1,600 row exits are expected. State explicitly that a direct cfun call does not consume budget. Also state that v2 can remove only about 2.88M of the reported 5.44M handoffs (2.56M divide plus 0.32M append). The 2.56M PC51 chain-ups remain.
4. **OOM wording.** Fix the OOM claim. `BENDER_OUT_OF_MEMORY` is `exit(1)` (`bender.h:419`), not a raise. Drop "raises on OOM" and the "OOM test hook" error-path test, or redefine that test as exit-status parity.
5. **Helper contract.**
   - Recompute argc after the poll as `stacktop-stackstart`.
   - Commit pc=K immediately before the cframe.
   - Derive argv only after the cframe.
   - Set no fiber resume flags except on the INTERRUPT exit.
   - Take no gclock and install no try.
   - Require the live word at K to be `JOP_CALL`. Calls through `callk`/`call1`/`calli` superops stay boundaries, because `vm_superop_call` has different semantics (`vm_superops.h:75+`; the selector currently lists them as boundaries, `native-main-region.ben:37`).
6. **Allowlist.** Keep the pointer compare inside `buffer.c` with a constant contract ID, rechecked against the live slot `s[E]` on every call after any reacquire. Refuse when either of these holds:
   - the build enables identical-code folding (`--icf=all`, `/OPT:ICF`), which can alias distinct cfuns to one address;
   - `bender_realloc` or `bender_malloc` are overridden (`bender.h:2998-2999`).
7. **Test matrix additions.**
   - A cfun error on the very first pixel, entered from the resume-entry `vm_native` (`vm.c:2712-2716`).
   - An error on the first append after a budget-exhaustion re-entry.
   - A foreign `NO_REALLOC` buffer that runs out mid-image after k successes, and after an earlier successful realloc. Compare count, bytes and stack-trace *text*.
   - `auto_suspend` set from inside the C frame by the test-cfun seam. Expect no K+1 poll; the next poll must land where the VM's does.
   - A call-poll interrupt on the first call after a post-GC re-gate fallback.
   - Cancelling a fiber parked by the call-poll interrupt at K.
   - A test-only cfun that raises a user5-9/debug signal, resumed with a value. Expect `stack[A]` = value and the PC skipped (`vm.c:2701-2702`).
   - The `stack_overflowed` flag armed during the cfun on the deeper native C stack. The VM must raise it at the next CALL.
   - v2 combined with `BENDER_NATIVE_PRIVATE=1`, with telemetry on and off.
   - A result slot that aliases the buffer or argument slot.
