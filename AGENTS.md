# Agent instructions

## AI authorship and wording

- Clearly distinguish AI-agent work from the user's contributions in explanations, documentation, benchmark reports, and summaries.
- In new code comments that credit AI work, explain the behavior or invariant first and name the model that did the work, for example `AI-authored by OpenAI GPT-6.3 Astra`. Credit a subagent's own model for its contribution. Leave historical credits intact when the authoring model cannot be verified.
- Describe code, tests, designs, and experiments produced by agents as **AI-authored**, **agent-implemented**, or **agent-generated**, as appropriate. Attribute user direction, requirements, and suggestions to the user without implying that the user implemented the work.
- Avoid terms such as "handwritten" or "hand-crafted" for agent-produced artifacts; these can imply human authorship. For example, say "the earlier agent-implemented worker-pool benchmark" rather than "the handwritten worker pool."
- Prefer accurate technical distinctions alongside attribution, such as "explicit library implementation" versus "compiler-generated implementation." Do not substitute "typed" or "streamed" unless that actually describes the mechanism.
- Preserve truthful attribution for existing human-authored or third-party work. Do not label all repository code as AI-authored or invent percentages of contribution.

## Markdown maintenance

- Keep architectural Markdown focused on current design decisions, differences
  between implementations, invariants and the source files that enforce them.
  Update the existing guide instead of adding a plan, progress log or handoff
  for each change. Keep transient coordination in the task or commit history.
- Read the implementation, build configuration and relevant tests before
  documenting behavior. Distinguish default, opt-in and unsupported paths.
  Prefer stable symbols and runnable checks to line numbers or suite totals.
- When architecture changes, update affected Markdown in the same commit.
  Delete obsolete or duplicate guidance once its useful details are covered.
  Check incoming links, generated references, build inputs and tests first.
  Run `make test-doc-sources` and `make test-bender-doc` after edits.
- Preserve user guides, book content, licenses, third-party attribution,
  release history, recovery instructions and reproducible benchmark evidence.
  Keep historical results tied to their measured revision. A historical
  handoff or proposal cannot establish current behavior or authorize work.

## Subagent model selection

Choose the cheapest model that can do the task safely. This applies to every delegation an agent makes while working in this repository.

- **Cheapest route** (`opengateway` / `deepseek/deepseek-v4.1-flash-ultrafast`; fall back to `claude-code` / `claude-sonnet-5-5` if that route fails): mechanical work. That covers behavior-preserving refactors and file splits that are proven by byte-identical outputs and full test suites, builds, test runs, measurement and timing runs, inventories and searches, and doc or comment fixes.
- **Mid tier** (`claude-code` / `claude-sonnet-5-5`): routine reviews, small bug fixes with clear scope, and test additions.
- **Strong tier** (`claude-code` / `claude-opus-5-5`): only where subtle correctness is at stake. That means new VM opcodes or interpreter changes, native code generation and specialization, GC, fiber, or concurrency runtime changes, compiler semantics changes, and independent reviews of those.
- When unsure, pick the cheaper tier and rely on the verification gates. Escalate a task to a stronger model only after the cheaper one fails or the review finds a real defect.

## Branches, worktrees, and agent handoffs

- Local `master` is the integration target. Before changing code, check the active branch, worktree, dirty files, and intended base commit. Never assume the main checkout is on `master` or that a clean status means the branch has been integrated.
- Keep task worktrees in `.bender-worktrees/` beside the main checkout, outside the repository and the system temporary directory. After each local `master` integration, reconcile the task worktrees as described below and remove the merged checkouts with `git worktree remove`. Retain branches, active checkouts, locked recovery copies and any work that still needs review or preservation.
- The coordinating agent assigns each writing agent an owner, scope, base SHA, and integration target. Use a named task branch and separate worktree for overlapping or long-running changes. A shared worktree is only for explicitly disjoint paths with one integration owner. Read-only reviews do not need a new worktree. Workers do not update `master`; the integration owner does.
- Before declaring an implementation task finished, preserve its intended changes in scoped commits (or, for work not ready to commit, in a recoverable named ref or verified patch/archive). A handoff must identify the branch/ref, worktree path, base and tip SHAs, files or scope, tests and their outcomes, and any remaining dirty or untracked changes. Check failed and interrupted agents' worktrees as well. Do not stage unrelated edits, private notes, generated builds, or raw benchmark captures wholesale. Record evidence needed for future decisions in tracked documentation or a verified artifact with an explicit retention location; ignored or temporary files alone are not a handoff.
- Review before integrating. Inspect ancestry and unique changes, including patch-equivalent or already superseded work. Prefer a fast-forward for a fully qualified descendant; use selective cherry-picks or a reviewed merge for divergent histories. Test the actual integrated result. Preserve nonmergeable, private, unverified, or deliberately divergent work with an explicit disposition and a recovery location instead of blindly merging it. Do not bypass correctness or benchmark gates to empty a branch.
- Reconcile before cleanup: check committed ancestry or equivalent patches on `master`, plus the worktree's staged, unstaged, and untracked files and any ignored artifacts required for recovery. Verify the destination commit(s), and report each item as integrated, already equivalent, intentionally preserved, or blocked. Never delete a branch or remove a worktree just because its agent exited or its name looks stale. Do not force, reset, stash, delete, or publish unrelated work without authorization.

## Reproducible test suites

- Before testing or benchmarking, start each qualification run with `make clean` in the task worktree, rebuild with the intended flags, and check `build/bender -v` against the intended commit. Keep Make invocations sequential. Preserve required evidence outside `build/` before cleanup. Do not clean a shared tree while another task is using it.
- Commit every new test suite, regression case, runner, and required fixture or deterministic fixture generator with the change it verifies. This applies to all agents and delegated work. Temporary directories may hold generated inputs, logs, and binaries, never the only copy of a test or its dependencies.
- Include ordinary regressions in `make test` (`test/suite*.ben` is discovered automatically). For specialized checks that require particular hardware, tools, or substantial resources, provide a tracked Make target and document its prerequisites and exact rerun command.
- Before integration, verify that the proposed commit contains the test sources and dependencies and that the documented command runs from a clean checkout without private files. Report the command and outcome in the handoff. A saved pass log alone is insufficient.

## Code organization

- File size targets: aim for 500 lines or fewer per source file; 1,000 lines is the ceiling. A file that grows past 1,000 lines must be refactored by splitting it into cohesive modules, each 1,000 lines or fewer (500 or fewer preferred), which the original includes or imports. Existing files over the ceiling are refactored as scheduled work, one at a time, with the same behavior-preservation proof as any split.
- Do not grow oversized files. `src/core/bytecode.c` (now split; see `docs/internals/bytecode-module-map.md`), `src/core/gc.c` (now split; see `docs/internals/gc-module-map.md`) and `tools/callgraph.ben` (now a driver over `tools/callgraph-*.ben` modules) must stay small: add new subsystems as new modules beside them, not inside them or their existing split modules.
- New runtime features go into their own cohesive module: for example, new opcodes or superinstructions, native inline/specialization runtime support, or descriptor and linkage machinery. Wire them in through a header and the existing build lists (Makefile, `meson.build`, amalgamation, `BENDER_INSTALLED_TOOLS` for tools).
- Only small, local fixes may still be made in place in an oversized file.
- When a refactor splits an existing file, keep behavior identical and prove it with byte-identical outputs (for example `make test-callgraph-golden`) plus the full test suites.
