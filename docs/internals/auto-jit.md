# Automatic specialization in desktop images

**Policy:** AOT first. On supported arm64 macOS builds the launcher enables a
small JIT for hot arithmetic functions that still run in the VM. No Clang,
Python, SDK, compiler service, or on-disk native cache is needed on the end
user's machine. This AI-authored initial tier is distinct from the experimental
[`bender-jit` Clang launcher](../../tools/desktop-jit/README.md).

```
bender app.ben
bender --aot app.ben --native --jit=auto -o app
bender --aot app.ben --native --pgo "training-args" --no-jit -o app
```

`--jit=auto` is the AOT default, also for plain and PGO-optimized images.
`--no-jit` omits the emitter from the generated C and sets the VM's irreversible
FFI-JIT sandbox bit before guest code runs. New language threads inherit it.
The flag preserves bytecode `eval`, non-code-generating FFI and offline PGO.
`bender --no-jit app.ben` applies the policy to a source run. `BENDER_JIT=off`
temporarily disables the *automatic tier*, useful for same-executable timing;
it is not the hard build flag. For a Make distribution without executable-memory
FFI implementations either, use `make NO_JIT=1`. The patched AOT header carries
that setting forward. Target macros exclude the emitter and the built-in
executable-memory primitives on iOS and Switch. This does not constrain
arbitrary third-party native code or imply platform certification.

**What is observed, proved, and guarded.** An ordinary Bender-to-Bender call or
tail call first sets up its real frame, completes the existing collection gate
and checks for an AOT descriptor. If there is none, the launcher can consider
a closed, fixed-arity leaf with at most eight slots, 8–32 add/subtract/multiply
instructions, and a return. No bytecode is patched. The encoder checks all
operands and proves initialization from arguments and prior writes. Live
argument guards establish finite numbers of magnitude at most 256; a separate
bound propagated through **every** arithmetic instruction proves no intermediate
can overflow. A shape that cannot be proved stays in the VM. A four-operation
experiment lost to its dispatch costs, hence the minimum length.

After 256 qualifying entries of a shape in the launcher's owner VM, the emitter
writes a bounded AArch64 straight-line block, publishes it read/execute, and
never makes it writable again. Failure to map or protect memory turns the
tier off; process policy is not relaxed. At most eight immutable pages live
until process exit. Code and cache keys contain no GC pointers. Neither the
cache nor a native descriptor is installed on a shared function definition.
Each entry rechecks words, frame layout, input guards and FP mode. A failed
guard has **no effects**: execute the original PC. A successful block writes
all changed slots back to the current VM frame, then executes the original VM
`RETURN`. No original call, backedge poll, allocation, barrier, or GC point
occurs within an admitted block. Captures, branches, calls, breakpoints,
active full profiling, non-default FP modes, sandboxed VMs, and other lanes
use the existing paths.

**PGO is evidence, not authority.** Cached profiles still guide offline AOT;
the full training collector still sees the original operations. The live
tier uses its own bounded counters on ordinary execution. Neither a type
hint nor 99.9% monomorphism proves the next argument, proves non-escape, or
removes a required write barrier. Bender's ordinary numbers are binary64;
register specialization does not mean promoting arbitrary numbers to int64
or replacing the tracing GC with reference counting. Replacing an already
installed AOT body, inlining dynamic calls, and deoptimizing a running loop
would require additional identity/invalidation and frame-materialization
proofs. Neither cold-start cost nor a fixed percentage of JIT speed on a
different device is guaranteed.

**Verify:** `python3 -I test/auto-jit-policy.py` runs the frame oracle and the
actual CLI/plain/native/PGO and hard-off image checks on arm64 macOS. With
`BENDER_JIT_REPORT=1` an auto launcher prints successful compilations, native
entries, input guard misses, and platform denial at process exit. A strict
no-JIT artifact has no such reporter.

In the [same-executable screen](../../bench/micro/desktop-jit/auto-screen.json),
an `eval`-created 24-operation Horner leaf executed natively 1,399,745 times
in the audit. A warm 200,000-call batch went from **25.745 to 9.836 ms**
(8/8 pairs); whole-process time went from 189.0 to 74.9 ms. Startup/load/exit
was measured separately. **All eight canonical Julia-port rows passed, but
none compiled an additional eligible leaf in that native AOT image.** Do not
attribute its suite timings to runtime specialization.
