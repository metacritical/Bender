# AI-authored main-region division quarantine

The opt-in boxed main-region generator must not emit native `div` or `divim`:
independent review found native IEEE/NaN-bit semantics lack a correctness GO.
Both instructions (and the existing `divd`/`divf` boundaries) return to the VM
at the original instruction; this remains true with `BENDER_NATIVE_MAIN_DIV`,
`BENDER_NATIVE_MAIN_REGION_V2`, or `BENDER_NATIVE_STRICT_DIV` enabled in any
combination. Other region operations and existing flag-dependent instrumentation
are unchanged. The standalone strict divide analysis remains available but no
production generator invokes its emitter. Generated C changes at these sites
are intentional VM boundaries, not golden regressions.
