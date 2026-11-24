# Apple arm64 scalar strict-FP qualification — NO-GO

This is AI-authored Phase C research, not a production change or a certification. The user requested Apple arm64 qualification and a fail-closed decision. **No concrete executable profile is certified.** `BENDER_NATIVE_STRICT_FP_BASIC` (bit 0) = **0 / NO-GO**; all other capability bits = **0 / unassigned**. `src/core/native_strict_fp.c` was not modified. Individual measurements below are narrowly positive evidence, not capability bits.

## Scope and platform

Measured on Apple M2 Pro, `arm64`, Darwin kernel `25.6.0` (`RELEASE_ARM64_T6020`), macOS `26.6.2` build `25G83`, Xcode SDK `27.2`; Apple clang `21.0.0 (clang-2100.4.1.1)`, target `arm64-apple-darwin25.6.0`. Repository HEAD `2315047232525154ff4faf124e06e9de4b1b521a`; the worktree, not just HEAD, was reviewed. Clang executable SHA-256 `fc5e3cbba6ad54059295cad716aacb05ace8235f5f7a6031f1d8c15d24bd6d66`. This is one machine and toolchain, not all Apple arm64 devices, OS versions, compiler versions, SDKs, architectures, build modes or embedders. No authoritative external Apple or Arm documentation was successfully retrieved for this research; bit interpretations below are test hypotheses confirmed only to the extent shown, not a platform ABI guarantee.

Existing project contracts were read: `typed-strict-fp-capability-design.md`, `typed-strict-fp-capability-adversarial-review.md`, `typed-residency-readiness-audit.md`, and `src/core/native_strict_fp.{c,h}`. The design requires artifact-bound compile/link attestation for both VM and generated executor, exact VM type/boxing/operation behavior, read-only thread-local environment checks, strict operation ordering and a host contract excluding asynchronous changes/observation. None is supplied by this scratch probe. Existing AOT flags include `-fno-trapping-math`, which is not the tested strict flag combination or evidence that traps are masked. The only currently defined bit is BASIC; remainder and libm are excluded from its proposed initial subset.

## Reproduction and provenance

The adjacent `strict-fp-apple-arm64-probe.c` and `strict-fp-apple-arm64-traps.c` are AI-authored scratch research artifacts, not production tests. They intentionally write FPCR/FPSR and cause fatal traps in **forked subprocesses**; do not use the first program as a capability check. The main probe saves the inherited FPCR/FPSR, masks exception enables before arithmetic, and restores both on success and handled fork/wait errors; the trap-only probe mutates FPCR only in children. Both check `fork`/`waitpid`, retry `EINTR`, and initialize status. Bits 8–12 and input-denormal enable bit 15 are masked before the parent performs rounding arithmetic. They do not include fault injection for those error paths or tests starting with nonzero inherited enables; the latter remains a source-inspected safeguard rather than a dynamic proof. Standard library calls can still affect errno and flags. Use an isolated process, disable core dumps, and use `pipefail` so `tee` cannot hide a probe failure. Commands actually executed for the final hardened rerun in `/tmp/janet-fp-safe.2tvJPV`:

```sh
root=$(mktemp -d /tmp/janet-fp-safe.XXXXXX)
cp docs/internals/strict-fp-apple-arm64-probe.c "$root/probe.c"
cp docs/internals/strict-fp-apple-arm64-traps.c "$root/traps.c"
cd "$root"
ulimit -c 0
set -o pipefail
clang -O2 -std=c11 -frounding-math -ftrapping-math -ffp-contract=off -fno-vectorize -fno-slp-vectorize -fno-fast-math probe.c -o probe
./probe | tee results.txt
otool -tvV probe > disassembly.txt
clang -### -O2 -std=c11 -frounding-math -ftrapping-math -ffp-contract=off -fno-vectorize -fno-slp-vectorize -fno-fast-math probe.c -o probe 2> compiler-driver.txt
clang -O2 -std=c11 -frounding-math -ftrapping-math -ffp-contract=off -fno-vectorize -fno-slp-vectorize -fno-fast-math traps.c -o traps
./traps | tee traps-results.txt
otool -tvV traps > traps-disassembly.txt
shasum -a 256 probe.c probe results.txt disassembly.txt compiler-driver.txt traps.c traps traps-results.txt traps-disassembly.txt
```

`-###` records driver construction only; it does not prove whole-program link semantics. The flags were accepted without diagnostics. Hashes of hardened rerun files, SHA-256 (binaries, disassembly and compiler-driver output may vary with compiler, temporary path or linker):

```text
b2b2a913240ddabe62c8570467da69423bf6e2fed7880c82c1441bbfc04d03f4  probe.c
9cc837af50840cda3076238da1b513ea768f1b703c58ce9acd4890e3dc64f284  probe
1a8967697f96d8897269a57ac6b7a0e3668d70ff43392d70d34c324f8a91b160  results.txt
c2147b58ed563b08135c2adc91f371a0793c7116d6caaff15cc50952ff83f05f  disassembly.txt
558743702c65ff30452f1e0d43b97b96732faa4e3f2eae0750bc22ff5b7622fe  compiler-driver.txt
d49c36a75cd25fbe280931c8469c578f227d5f0872dc1f4403ff32ff7a7e7d75  traps.c
7413c86161d25885fbe2d8e3518d36e555573fe76f98ed8966960fb6b3b4d695  traps
871872f7de931798f34d6afc10837d4eda4e487277ce57a1adbd822525bb7c0e  traps-results.txt
eff4591e167e19ab4e8e8394fe65e110f8673a4ea3840ce418501bdb61b14d88  traps-disassembly.txt
```

## Observations

Initial FPCR and FPSR were both `0`, and `fegetround()` returned `0`; this says nothing about a later executing thread. Hex values below represent raw binary64 results and raw FPSR; clearing FPSR is an intentional experimental action, prohibited for the future read-only capability check.

* FPCR bits 23:22 written as 0, 1, 2, 3 read back respectively `0`, `400000`, `800000`, `c00000`. `1 + 2^-53` returned respectively `3ff0000000000000`, `3ff0000000000001`, `3ff0000000000000`, `3ff0000000000000`; FPSR `10` each. This matches nearest-even, toward +infinity, toward -infinity and toward zero for this positive tie only.
* With these controls cleared, `fff8000000001234 + 1` yielded `fff8000000001234`, FPSR 0; signaling `fff0000000001234 + 1` yielded `fff8000000001234`, FPSR 1. Positive/negative qNaN pair returned first operand `7ff8000000001111`, FPSR 0; sNaN pair returned quieted first operand `7ff8000000001111`, FPSR 1. These are not exhaustive NaN propagation rules or VM boxing/tag equivalence.
* Smallest subnormal times 1 returned `0000000000000001`, FPSR 0; minimum normal times 0.5 returned `0008000000000000`, FPSR 0. With FPCR bit 24 set and read back (`1000000`), the same operations returned zero, with FPSR `80` and `8` respectively. With bit 25 set and read back (`2000000`), the negative sNaN case returned default `7ff8000000000000`, FPSR 1. Runtime acceptance must reject incompatible FZ/DN states, subject to the complete architecture contract, not just these tests.
* Scalar 1/0 returned positive infinity `7ff0000000000000`, FPSR 2; 0/0 returned `7ff8000000000000`, FPSR 1. `fmod(5.5, 2)` returned `3ff8000000000000`, FPSR 0, but is a library call. No errno matrix, signed-zero/remainder edge cases, or VM differential was tested.
* In separate subprocesses, FPCR exception enable bits 8 through 12 each read back set. Invalid 0/0, division by zero, overflow, inexact underflow and inexact 1/3 each terminated its child by signal **4 (SIGILL)**, not a normal exit. This is an observed local result, not a documented universal signal ABI. No signal handler was installed; no signal-frame PC, flags, signal code, state publication or recovery was examined. Input-denormal enable bit 15 and combined enables were not separately tested.

Final linked `otool -tvV` shows `_add` = `fadd d0,d0,d1; ret`, `_mul` = `fmul d0,d0,d1; ret`, `_divd` = `fdiv d0,d0,d1; ret`; no calls inside these functions. `_madd` has separate `fmul` and `fadd`, no FMA or calls. `_array` uses scalar `fadd` instructions with paired scalar loads/stores, not packed arithmetic, although its loop is unrolled. `_remd` calls the `_fmod` symbol stub. This is exactly the audited tiny linked probe, not the interpreter, generated executor or LTO build. No claim of no reordering across VM opcode boundaries follows from these snippets.

## Gates and decision

| Gate | Status | Reason |
|---|---|---|
| Observed scalar hardware / strict compiler flags | Narrow experimental GO only | Local scalar instructions, round controls, NaNs, subnormals and exceptions observed as above; no general guarantee. |
| FPCR read-only runtime adapter | NO-GO | No adapter, known-bit/unknown-bit policy, register-access compiler proof or adversarial refusal tests; tests mutate control registers and flags. |
| Traps and async host contract | NO-GO | Enables demonstrably work; no enforceable region contract, asynchronous state/reentry proof, handler semantics or prestate publication. |
| VM/executor bitwise, flags and errno equivalence | NO-GO | No actual bytecode differential, type/boxing/tag collision, multi-operation ordering, sticky flags or errno proof. |
| Build and artifact attestation | NO-GO | Scratch flags only; no verified effective flags and linked code for interpreter and executor together, LTO/mixed build/staleness checks, or named supported representation. |
| `BENDER_NATIVE_STRICT_FP_BASIC` | **0 / NO-GO** | All applicable gates must pass; these do not. |

Next qualification requires authoritative architecture/OS documentation and an independent review; a fixed representation, exact interpreter and executor binaries and compiler/link policies; disassembly of real emitted paths; read-only control queries preserving errno and all flags; differential and adversarial tests including every relevant trap/flag and asynchronous contract; and rejection of all unqualified artifacts and environments. Do not infer permission from the scratch observations or set a production capability bit.
