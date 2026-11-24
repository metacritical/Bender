# Phase A Commit Split Inspection

## Objective

Inspect the current dirty Janet/Bender working tree and produce an exact, dependency-aware six-commit plan. Do not edit production files, stage changes, regenerate artifacts, or create commits until the user confirms the plan.

## Method

1. Record the current branch, status, diff summary, untracked-file inventory, and build-list changes.
2. Classify every changed or untracked file into one of the proposed commits or an explicit exclusion/quarantine bucket.
3. Check cross-commit dependencies in Makefile, Meson, boot/amalgamation lists, headers, tests, and documentation.
4. Identify files that combine concerns and would require patch-level splitting rather than whole-file staging.
5. Present the proposed commit order, exact file/path groups, patch-split notes, verification commands, and unresolved choices for user confirmation.

## Proposed Commit Themes to Validate

1. N3 repairs and native-division quarantines.
2. Guarded array fast paths, scalar audit, and default-full GC barrier policy.
3. POSIX registry R0 synchronization and Windows/Plan 9 fail-closed gates.
4. Experimental captured numeric-state leaf and its telemetry/tests.
5. Analysis-only C0–C3 and zero/non-authorizing execution scaffolding.
6. Benchmark ports, internal documentation, review evidence, and final certification records.

## Invariants

- No `git add`, `git commit`, reset, checkout, cleanup, or deletion.
- Preserve the dirty working tree exactly.
- Explicitly list untracked scratch/debug artifacts that should not be committed.
- Each proposed commit must be buildable or clearly identify why it depends on an immediately preceding commit.
- Unsafe candidates stay quarantined, default-off, or hard-disabled as currently certified.