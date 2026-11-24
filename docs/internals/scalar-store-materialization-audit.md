# AI-authored scalar store-materialization audit

`BENDER_NATIVE_SCALAR_AUDIT=1` enables a diagnostic in generated native scalar loops. It tracks scalar writes separately from operational dirty flags and checks every tracked slot after the loop's actual boxed writeback, on generic side exits and firing polls. Numbers are compared bitwise, including signed zero; boolean and nil tags are checked. The audit starts only after entry guards succeed. `NX_FLUSH` remains telemetry only.

This is **not Stage-0 GC root-publication coverage**. The expected tag and payload are the operational scalar locals, so the check does not prove that those locals implement the source semantics. It does not verify pointer residency, GC roots, other executor families, or complete publication at every runtime boundary. It does not change GC root selection.

Run `make NATIVE_EXECUTORS=1 test-native-scalar-audit` for the AI-authored positive differential and missing-store, wrong-value, and missing-dirty-bit mutants, with write-tag optimization enabled and disabled. The same audit flag is applied to generated C and the runtime in this test.
