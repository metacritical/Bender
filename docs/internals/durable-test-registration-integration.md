# Durable regression registration integration

AI-authored integration record following the user's request that validated regression fixtures be enforced by the repository test workflow.

## History and reviewed evidence

Merge `a14e8f13f403301b0d3dc0ce7fe2b610d4399e51` preserves registration `a5b4f847`, deterministic future-test repair `f43c5541`, and evidence `282c2474`. Main was clean at `52b24884` before merging. The merged tree exactly matched the independently reviewed branch.

`test/results/durable-registration-52b24884/README.md` records the complete restarted validation, initial failure, bounded comparisons and limitations. Its manifest SHA256 is `8b46ebfdecbdd96d1ad7e9b006c907830da3be740ceda312a67db49b4e6ca0a7`. The new tests are registered through Make and focused POSIX CI; remote CI and universal platform coverage have not been claimed.

## Actual post-merge smoke

Using main-worktree products, assertions enabled, native disabled, `CFLAGS=-O2 -g -ffp-contract=off`, lanes zero, pages one, and private cache/AOT/temp directories, these commands exited zero:

1. `make -j2 test-callback-refresh test-array-ensure`: both registered source checks, 72 callback combinations and array validation/OOM/GC checks passed. This focused Make invocation allowed the two independent targets to run concurrently; it was not a timing measurement or a repeat of the serial premerge regression phase.
2. `python3 test/native-pure-fallback-runner-test.py`: three safe contract tests passed.
3. `./build/bender test/suite-native-pure-leaf-source.ben`: source-byte and malformed-ID checks passed.
4. `./build/bender test/suite-future.ben`: 22/22 assertions passed with explicit readiness synchronization.

Profiling remained enabled for the language suites, with output confined to the private cache. Existing compile/runtime warnings were preserved. No full native/LENGTH matrix was repeated: the merged source equals the already-validated tree. These smoke checks are not performance measurements.

Command records, raw outputs, selected environment and runtime/header/archive/amalgamation hashes are retained at `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/registration-postmerge-a14e8f13-rwm5wi_a/`.

## Remaining scope

This closes the audited registration gap for the integrated fallback, LENGTH, source-byte, array-ensure and callback regressions under the documented targets. It does not assert all historical tests, optional modes, MSVC/Meson or experimental inline-eight sanitizer matrices run by default. Ordinary `make` remains build-only; `make test` and the documented specialized CI targets enforce their respective regressions. The callable-array optimization remains separate and unmerged. No push occurred.
