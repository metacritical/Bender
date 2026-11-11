# Integrated C0 inventory and inliner correctness verification

The user-directed AI-authored compiler inventory and separately verified inliner correction were integrated by fast-forward to `4a7f7235` after the implementing agent stopped and independent reviews/remedies completed. No source or test conflict/resolution was needed.

## Integrated capability

- Explicit `compile/escape-report` bounded bytecode constructor/capture-shape inventory, available without AOT/native/PGO.
- All escape verdicts remain unknown/not-analyzed, reuse eligibility false and dynamic weight nil. This is not completed escape analysis, an allocation optimization or a native-eligibility change.
- Separate commit `8fcda760` fixes preexisting signed-shift undefined behavior at the two inlined relative-branch encoding sites, without changing accepted ranges or optimizer policy.

## Final pre-integration gates

See `compiler-c0-inventory-verification.md` and `compiler-c0-inventory-evidence.json` for full provenance. On exact source/test revision `8fcda760`:

- Normal build and full tests passed; lane matrix579/579 passed.
- Restarted fatal ASan+UBSan sequence:31 driver commands passed;54 logs scanned with no fatal diagnostics. Actual test-run counts differ from command count and are documented.
- Actual native off/on inventory witness and existing closure source-eval/generated-executor smoke passed. The latter is not full native-image coverage.
- Bytecode-image AOT output parity passed; profiling-normal stderr is separately classified; profiling-disabled silence controls passed.

## Parent checks on integrated master

On master `4a7f7235`, serially:

- `make -j1 all`: exit0.
- `test/suite-compile-escape-report.ben`:65/65, exit0.
- `test/fixtures/inline-branch-encoding.ben`: compile/execution parity, exit0.
- Existing compiler and assembler suites: exit0.
- `sh test/suite-compile-escape-report.sh`: source-verified isolated generation, stale-generation rejection, C inventory contracts, actual branch encoding/execution regression and65/65 report suite, exit0.
- `git diff 8fcda760..HEAD -- src test`: empty.
- Source/test/docs whitespace check: passed.
- Held streaming runtime commit `6190c0dd` is not an ancestor of integrated master.
- Working tree clean before this integration note. No push.

Integrated normal artifact SHA256:

```text
f5b2b3a009c78c0a32cb805e8e6c64098cc07b6f33d737841e4cae9ff33e7a58 build/bender
39869f35e2c58e585180045b80339de14a10abfb0b3085f8c4d4a771a2773ee6 build/libbender.a
```

Parent records/raw logs remain in `tmp/c0-integrated-master/`; its source-verified fixture generation is `tmp/c0-fixtures/run-5PX4mIms`. Full suite/lane/sanitizer gates were run before integration, not repeated in full by the parent; source parity and focused rebuilt checks are the integration evidence. Artifact identity across worktrees is not claimed.

## Limits and next work

ASan fiber-stack warnings, disabled stack instrumentation/leak detection and nonhermetic toolchain environment remain explicit. Report budgets concern accounted requests, not RSS; unsupported forged backing memory is outside the contract. Inventory metadata grants no storage-reuse or native permission.

Sound escape/capture analysis, reusable/scoped allocation and flat captures, plus VM/native destination passing, bounds-check elimination, top caching, safe deoptimization and closure/resumable coverage are later work. No performance improvement is claimed for this diagnostic step. All held streaming experiments are preserved separately.
