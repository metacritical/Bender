# Nursery C1b acceptance evidence — 2026-11-29

AI-authored report, directed by the user. Tested detached HEAD `3c83f159d292b4e87d038112fcff06faa2f0d3fb` in a scratch worktree on macOS arm64. This is **not a clean acceptance**: strict stdout parity did not hold, and three suite invocations failed or timed out. No performance conclusion is made from instrumented runs. Independent strong review was not performed here.

Raw logs, per-suite statuses, stdout diffs, fixture mutation logs, extracted text, and SHA-256 manifest are retained at `/private/tmp/c1b-acceptance-logs/` (`SHA256SUMS`). These are local temporary artifacts, not version-controlled. Steps ran sequentially; `make -j8` and scripts may internally parallelize.

## Build and gate matrix

| Gate | Scope | Result / exit |
|---|---|---|
| Default build | `make -j8` | 0 |
| Default `__TEXT,__text` | binary SHA-256 | `1bd97bdcd1f8834bc22eee1700f67d031c2861faf8f36c04524767d8c2720ef3` |
| Diagnostic build | clean; `CFLAGS=-O2 -g -DBENDER_GC_PRESSURE_ORACLE=1 -DBENDER_NURSERY_COUNT=1` | 0 |
| Full .ben stdout parity | 186 suites, count on/off, pressure oracle on | 16 differing stdout pairs; 3 nonzero invocations, below |
| HEAP_VERIFY + GC_VERIFY | 18 GC suites, both arenas, both builds, old-holders unset | 72/72 exit 0 |
| Same plus OLD_HOLDERS | 18 GC suites, both arenas, both builds | 56/72 exit 0; 16 known-pattern failures below |
| `test-gc-nursery` | both arenas internally, recorder and mutant | 0 |
| `test-gc-nursery-walk` | both arenas internally | 0 |
| `test-gc-nursery-narrow-global` | both arenas internally | 0 |
| `test-gc-nursery-ledger` | both arenas internally, three mutants | 0 |
| `test-gc-nursery-census` | both arenas internally, includes real fixture | 0 |
| `test-gc-pressure` | separate arena 0 and arena 1 invocations | 0 / 0 |
| `tools/asan-arena.sh` | script's arena off and on | 0; 16/16 each |
| `test-callback-refresh` | 72 ordinary contracts | 0 |
| `test-callgraph-golden` | real worktree/common Git directory, 492 cases against HEAD | 0 |
| `git diff --check` | scratch tracked diff before evidence doc | 0 |

The otool extraction was `otool -X -s __TEXT __text build/bender`; each 32-bit hex word was decoded little-endian to produce `default-text.bin`. The textual otool output SHA-256 is `6a1bcb5072e79002a21d91ac68fb9afb2d47887aed1a817adeace601a738a1a4`. Only the candidate default build was measured: baseline/candidate compile-off text identity was **not established**. The diagnostic flags are debug builds without `NDEBUG`; recorder, walker, ledger and census share the nursery flag. The runtime diagnostic runs set both `BENDER_NURSERY_COUNT=1` and `BENDER_GC_PRESSURE_ORACLE=1` unless explicitly testing count-off.

## Stdout parity

Each `test/suite*.ben` ran separately with `BENDER_LANES=0`, pressure oracle on, and count on (`1`) then off (`0`), with stdout and stderr captured separately. Each run had a 180-second outer alarm. The 16 byte-different stdout pairs are: `suite-aot-multiseed`, `suite-aot-profile-env`, `suite-aot-quantum`, `suite-aot-release`, `suite-aot-size`, `suite-callgraph`, `suite-dce-harness`, `suite-dce-reachable`, `suite-dce-strip`, `suite-native-abi-types`, `suite-native-array-result`, `suite-native-keyword`, `suite-native-string`, `suite-native-struct-shape`, `suite-native-void`, and `suite-tvec-aot`. Raw diffs are in `parity/*.diff`. All 16 match after replacing only numeric hyphen-suffixed path components immediately before `/` with a common marker; this is not a substitute for strict byte parity. Other 170 pairs match as captured, including incomplete outputs from any failed run; that is not proof of equivalent completion.

`parity-status.txt` records every exit. `suite-codegen-inc3` exits 1 in both modes: its line 189 subprocess-output assertion sees `[pressure-oracle]` when inherited diagnostic stderr is parsed. `suite-fast-exit-aot` count-on exits 142 at the outer alarm; count-off exits 0. The suite captures child stdout and stderr via separate pipes sequentially, so diagnostics filling the stderr pipe are a plausible hang mechanism, not a proven root cause. All other invocations exit 0. Thus parity and full-suite acceptance remain unresolved.

## OLD_HOLDERS classification

For every combination of default/diagnostic build and arena 0/1, exactly these four suites fail: `suite-gc-barrier-pages` (134), `suite-gc-env-queue` (134), `suite-gc-minor` (134), and `suite-gc-owner0-barrier` (1). Their logs report `gc-verify: young unmarked ... via struct-value`, matching the named suites and diagnostic category in `docs/internals/gc-verifier-failure-triage.md`. Classify these as **known-triaged pattern**, not independently re-proven false positives for these particular runs. No other OLD_HOLDERS failures occurred. Ordinary verification omitted the variable entirely: the flag is presence-based, so setting it to `0` would still enable it. An initial aborted attempt using `0` is retained as `gc-status.txt` and is excluded from the matrix; corrected results are in `gc-corrected-status.txt` and `gc-{default,diagnostic}/`.

The fixture targets exercise their bundled mutation checks; this report does not claim independent coverage of every hypothetical mutation listed in §7.
