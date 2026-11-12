# Callback refresh regression

AI-authored test registration for the separately reviewed synchronous callback stack-refresh correction.

`make test-callback-refresh` runs the Python source-order and generated-source correspondence checks, compiles the existing 72-case ordinary C fixture against the current generated amalgamation, then runs it. `make test` includes this target. Ordinary `make`/`make all` remains build-only. No forced stack relocation, stale-storage inspection or baseline-crash mode is run.

The target uses `HOSTCC`, `BUILD_CFLAGS` (including CFLAGS, configured headers and native ABI), `LDFLAGS`, `CLIBS` and `RUN`; `-UNDEBUG` ensures fixture assertions. Pass the same configuration/compiler/native/sanitizer settings to build and test. For example, keep CFLAGS/LDFLAGS in the environment across both invocations, as POSIX sanitizer CI now does. `make` does not persist arbitrary prior CFLAGS automatically. Cross builds must retain compiler and RUN settings during tests. Python3 must be present; -O/PYTHONOPTIMIZE fails explicitly.

Requires a full generated amalgamation, matching header/library/runtime build and the normal VM/fiber configuration. Missing/image-only/BENDER_NO_AMALG or stale generated VM source is an explicit failure, not a skipped pass. Make's native-mode dependencies rebuild on transitions; never omit NATIVE_EXECUTORS=1 at the test invocation if testing a native-on build.

POSIX/MinGW/cross-RUN Make workflows invoke the target through make test. CI retains cross compiler flags and installs Python where needed. MSVC build_win and Meson minimal builds use different build/test systems and are NOT silently described as covered by this Make target; no MSVC-specific adaptation is provided here. A separate supported CI hook is the existing POSIX make-test matrix, now mandatory. GCC/Clang sanitizers use the caller's existing supported flags: no LLVM-only exclusions or new suppressions are injected by this target.

Runtime callback assertions check authoritative fiber/frame/function/PC, not the VM's local cached stack after return; lexical ordering is separate evidence. Collection requests may be deferred by the runtime. These ordinary tests do not establish backing-movement, cancellation or arbitrary frame-mutation coverage.

The default test inventory gains one callback regression entry (two Python checks plus one C-fixture run), in addition to144 .ben suites,48 examples and lane-stop:194 top-level entries. The stock lane-matrix script has its own inventory and is unchanged (582 records); it does not discover this C target. The make examples loop now propagates the first failure rather than potentially masking an earlier failure.
