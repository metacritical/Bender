# AI-authored legacy S4b division quarantine

Ordinary loop executors now exit to the VM at `div` and `divim`, before
performing the operation. The previous native C expression could change a
quiet NaN's sign or payload compared with the interpreter. Neither S4b's
runtime bit nor the strict-division code-generation flags bypass this boundary.
This change does not alter explicitly selected main-region experimental tools.

Rollback: reverting the removal of the S4b branch in `tools/loop-executor.ben`
restores the unsafe native division behavior; do not do so without proving
bit-exact VM parity across supported compilers, architectures, boxing modes,
and floating-point environments. Regenerate native artifacts after either
change; previously generated native executors are not retroactively quarantined.
