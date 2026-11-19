# JIT feasibility probe evidence

AI-authored, user-directed. See [../jit-design.md](../jit-design.md) for interpretation, exact scopes and limitations. No timed workload runs; compiler intervals and tiny untimed correctness/OS probes only. Compiler products stayed in `/tmp/jit-probe`, without system installation.

## Files

- `probe.py` → `commands.json`, `summary.json`, `input.json`, `clang-O*-disassembly.txt`: Apple clang compile+link trials, local Goose-vendored TinyCC build and initial compatibility failure.
- `extra.py` / `extra-commands.json`: SDK, fresh dylib signing/loading and MAP_JIT entitlement matrix.
- `backends.py` / `backend-commands.json`: libtcc language-extension controls, control executor, initial ORC telemetry/TLS failure, successful hardened dylib exception.
- `final.py` / `final-commands.json`: ORC telemetry-off bitcode/materialization, control symbol counts, retained unresolved-runtime-install-name loader failure.
- `tcc-shim.py` / `tcc-shim-commands.json`: final successful real executor compile/relocate and tiny PBM parity. Four earlier attempt logs are retained separately, including build failure, TLS/symbol failures and an initial quantum-interrupt harness assertion. No final success is inferred from those failed attempts.
- `tcc-parity.c`: bounded frame/capture harness, host runtime symbols, telemetry-off/probe-only TLS override. It constructs VM frames directly and emits 16×16 PBMs; it does not implement runtime JIT installation.
- `poll-shim.diff`: precisely scoped header-copy experiment, not a runtime source change or portable atomic implementation.
- `audit.py` / `audited-counts.json`: offline correction excluding 23 data words decoded as UDF by Apple otool. Original `summary.json` deliberately retains raw counts; design table uses audited values.
- `input-native.c`, `executor.c`, `control.c`: frozen existing generated input and derived one-descriptor units, not new production source. Exact best source/unit hashes are in `input.json`.
- `platform.c`, `tcc-memory.c`, `orc.cpp`: tiny compiled probe hosts.

Run from repository root, with the matching runtime/headers and the existing `tmp/goose/third_party/tinycc` checkout: `python3 docs/internals/jit-probes/probe.py`, then the same directory's `extra.py`, `backends.py`, `final.py`, `tcc-shim.py`, `audit.py`. The first two input extraction scripts use retained inputs when the original `/tmp/aot-*` cohort has disappeared. They overwrite logs/products in their own scope; archive evidence first if comparing a later host. The TinyCC config version label in the local probe is a probe label; source provenance is the Goose vendored README, not that string.

Numbers are small-sample observations, not throughput results or generally applicable backend rankings. Original telemetry-on and telemetry-off units are not interchangeable performance measurements. Successful ORC materialization does not validate execution semantics. The actual executor parity probe uses Apple clang O2 vs TinyCC (explicit local shims), plus the interpreter, with no clocks around workload execution.
