# Offline Clang PGO probe (P6)

AI-authored experiment. The probe uses the extended nsieve check case
(`nsieve.ben 4`) and an already built Bender. It exercises Clang PGO on the
generated launcher and native executor C. The prebuilt runtime archive is
common to all arms. The experiment does not change the AOT driver or enroll
a panel timing arm.

## Run it

Use Python 3.10 or newer, a prebuilt `build/bender` and `build/libbender.a`,
and a C toolchain. A successful Clang PGO run needs `clang` and
`llvm-profdata` from the same installation. On macOS the runner uses the
active Xcode SDK and discovers the tools via `xcrun`. Use a new `--out`
directory for every invocation. Commands below run from the probe checkout.

```sh
make test-panel-clang-pgo
make -j4 NATIVE_EXECUTORS=1 check-panel-clang-pgo PGO_PROBE_OUT=build/clang-pgo-fresh

donor="$PWD"
out=$(mktemp -d "${TMPDIR:-/tmp}/bender-p6.XXXXXX")
python3 -B bench/micro/panel/clang_pgo.py --repo "$donor" \
  --p8 "$donor/build/p8-newline" --out "$out/retained"

python3 -B bench/micro/panel/clang_pgo.py --repo "$donor" \
  --p8 "$donor/build/p8-newline" --profdata /nonexistent/llvm-profdata \
  --out "$out/unsupported"
```

The first two Make commands work from a clean checkout. The optional
retained run requires the original `results.json`, the nsieve
observations and build logs, and the published cache at the paths in the
receipt. The retained executable is optional because panel cleanup may have
removed it. When it exists, the probe verifies its recorded digest and
executes it with the oracle. The donor's Git database must contain the P8
receipt revision; the runner extracts its tracked tools and headers into
scratch so a later tools change in the donor checkout cannot alter the
retained experiment.

Without a retained run, use `--fresh-p8` with a prebuilt checkout and its
matching tools. This runs the existing P8 training sequence for nsieve only,
in a private cache. It still requires a real third-build publication.

```sh
python3 -B bench/micro/panel/clang_pgo.py --repo "$donor" \
  --fresh-p8 --out "$out/fresh"
```

## Gates and receipts

1. Validate the source identity, compiler/target stamp, two replayable
   observations, stdout digests, and third-build publication and install
   receipt. Re-merge the copied observations with `profile-merge.ben` and
   require byte equality with the published profile. Run the hard no-JIT VM
   oracle and compare stdout with both the published oracle and the stock
   expected output.
2. Emit cold `--native --no-auto-pgo --no-jit` C. Separately, emit
   Bender-trained C from the validated published profile and require a
   `profile-seed nsieve` diagnostic. Link each reference without Clang
   instrumentation and check its output. The Bender-trained reference becomes
   the probe's installed fallback in scratch.
3. Clang-instrument the trained C and replay the two verified invocations,
   each with a fresh `LLVM_PROFILE_FILE`. Check stdout, require positive
   executor counters in both raw profiles, and verify that the indexed
   profile sums those counts. Clang must reject a valid unrelated indexed
   profile. Profile-use compiles make missing and out-of-date profile
   diagnostics fatal; the generated executor's front-end IR must acquire
   profile metadata absent in plain IR. The final profile-use executable
   must match the same oracle byte for byte.

`receipt.json` reports `verified`, `unsupported`, or `failed`. Failure
returns nonzero and selects no candidate. Missing/incompatible tools or a
failed optional-tool capability check select the already checked
Bender-trained reference; the runner repeats its oracle check and verifies
its inode, mtime and content digest are unchanged. Evidence errors and errors
after starting the actual Clang trial fail the probe. Neither selection
writes over a retained P8 output.

The text receipt directory preserves per-command stdout, stderr and wall
cost; `native-ir-profile.json` records the executor metadata and the
`inspect-*.stdout` files contain the LLVM counters. The phases separate
Bender emission, ordinary reference builds, instrumented build and replay,
LLVM merge, profile-use build, and program execution. Fresh P8 training has a
separate total and copies its text evidence. Generated C, IR, executable
files and LLVM binary profiles remain in scratch and are removed on exit.

## Qualification on 2026-12-15

On macOS arm64 with Apple Clang and LLVM 21.0.0, the retained P8 nsieve
entry re-merged to the published profile and reproduced the 93-byte oracle.
The two LLVM observations recorded 6 `nx_1` entries each, and the merged
profile showed 12. The profile-use IR added branch weights such as `7, 1`
to `nx_1`; its entry-count metadata was `0`, so the metadata witness is the
new branch weights together with the separate `llvm-profdata` count.
The unrelated indexed profile failed with `-Wprofile-instr-unprofiled`.
The fresh nsieve-only path also verified. With an absent `llvm-profdata`,
the probe selected the unchanged Bender-trained reference and produced no
Clang PGO candidate.

Text receipts are retained under the session's approved `opencode` temp
directory as `p6-clang-retained-v7/`, `p6-clang-fresh-v2/` and
`p6-clang-unsupported-v3/`. The matching commands and controls above are
tracked. These short runs establish functionality and byte parity on the
training workload. They don't establish generalization, runtime-library
PGO, cross-platform support, or a wall-time improvement.
