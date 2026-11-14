# Agent instructions

## AI authorship and wording

- Clearly distinguish AI-agent work from the user's contributions in explanations, documentation, benchmark reports, and summaries.
- Describe code, tests, designs, and experiments produced by agents as **AI-authored**, **agent-implemented**, or **agent-generated**, as appropriate. Attribute user direction, requirements, and suggestions to the user without implying that the user implemented the work.
- Avoid terms such as "handwritten" or "hand-crafted" for agent-produced artifacts; these can imply human authorship. For example, say "the earlier agent-implemented worker-pool benchmark" rather than "the handwritten worker pool."
- Prefer accurate technical distinctions alongside attribution, such as "explicit library implementation" versus "compiler-generated implementation." Do not substitute "typed" or "streamed" unless that actually describes the mechanism.
- Preserve truthful attribution for existing human-authored or third-party work. Do not label all repository code as AI-authored or invent percentages of contribution.

## Code organization

- File size targets: aim for 500 lines or fewer per source file; 1,000 lines is the ceiling. A file that grows past 1,000 lines must be refactored by splitting it into cohesive modules, each 1,000 lines or fewer (500 or fewer preferred), which the original includes or imports. Existing files over the ceiling are refactored as scheduled work, one at a time, with the same behavior-preservation proof as any split.
- Do not grow oversized files. `src/core/bytecode.c` (now split; see `docs/internals/bytecode-module-map.md`) and `tools/callgraph.ben` (now a driver over `tools/callgraph-*.ben` modules) must stay small: add new subsystems as new modules beside them, not inside them or their existing split modules.
- New runtime features go into their own cohesive module: for example, new opcodes or superinstructions, native inline/specialization runtime support, or descriptor and linkage machinery. Wire them in through a header and the existing build lists (Makefile, `meson.build`, amalgamation, `BENDER_INSTALLED_TOOLS` for tools).
- Only small, local fixes may still be made in place in an oversized file.
- When a refactor splits an existing file, keep behavior identical and prove it with byte-identical outputs (for example `make test-callgraph-golden`) plus the full test suites.
