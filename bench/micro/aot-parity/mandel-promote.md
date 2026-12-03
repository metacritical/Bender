# Opt-in whole-suite Mandelbrot AOT arm

AI-authored benchmark lowering under user direction. `panel.py
--mandel-register` adds a native-AOT arm beside the selected combined arm:
`combined_normal_mandel` with `--normal-prep`, or `combined_mandel` without
it. The pair shares the exact suite source, AOT image, executor manifest,
runtime archive and link flags. Canonical sources, ABI, ordinary `--aot`,
and panels without the flag are unchanged.

The post-emit transform requires a unique match for all 23 encoded words,
the audited C prelude and the complete executor and descriptor, normalizing
only the emitted ID. It accepts the [proved prototype](mandel-register.md)
and the panel variant, which adds an `#undef` for TVEC; it does not select
by name. Both normal descriptor registration paths are retained. In this
opt-in panel, only the matched executor has telemetry disabled, in every
Bender arm; all other executors retain telemetry and the existing
installed-work gate. The promotion reuses the prototype's finite-domain
bit guard and FP bounds without modification.

The promoted path publishes the same seven slots before **every** original
poll, including nonfiring and expiring polls. It returns interruption at
PC21; resume, all other nonzero-PC entries, and out-of-domain inputs
(including non-finite values) use the original executor.

## Untimed gates

The [path-free receipt](mandel-promote.verify.json) records 1,265 comparisons
of slots, FP flags, PC/result and quantum using the real poll, both at the
panel link flags and with Clang strict FP. Each build covers signed zero,
all four rounding modes, arbitrary PC entry, 450 parks and 80 resumes.
Five mutations of the shape or registration were refused.
The promoted whole-suite native C matched the VM's 546-point grid and all
five other shared witness files byte-for-byte, and passed the Julia vector
oracle. Attestation-only links of the same C recorded 546 promoted entries
in the shared grid and in one untimed invocation of the unchanged timed
`mandelperf` caller, which returned 14,791. Scored links have no attestation
hook. Disassembly of the promoted suite shows the loop carrying both
components and the count in `d15`, `d13` and `d8` across the native poll
while still publishing the slots before it.

The seven-arm smoke passed the existing exact-return, full print, native
registration and work, full DGEMM, and Julia suite gates. No scored blocks
were run.

## Prepared scoring command (not run)

From a checkout containing this change on Apple Clang arm64:

```sh
make -j8 NATIVE_EXECUTORS=1
python3 -B bench/micro/aot-parity/panel.py NEW_OUTPUT --runtime . \
  --direct-print --normal-prep bench/micro/aot-parity/normal.py \
  --mandel-register --cycles 2
```

Use a fresh output directory; add `--smoke` to run the gates without scored
blocks. The seven-arm score uses two balanced cycles including Julia.
This is one recognized scalar-loop shape, not a general vectorizer.
The standalone prototype timing is not a whole-suite score or parity claim.
