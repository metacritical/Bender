# callgraph golden fixtures

Agent-generated inputs for `test/callgraph-golden.sh` (`make test-callgraph-golden`).

- `cg-*.ben`: a snapshot of the inline fixtures that `test/suite-callgraph.ben`
  writes to `/tmp/cg-*.ben`, extracted verbatim from that suite's string
  literals. `cg-dynamic-hint-entry.ben` requires its module by a relative path
  instead of `/tmp`. `cg-ext-decls.ben` is the `--externs` file for
  `cg-ext.ben`; `cg-dynamic-hint-module.ben` is only reached through that require.
- `profile-*.jdn`: malformed PGO profiles for the validators' refusal paths.
- `linked/`: the imported-module kernel fixture of `test/suite-native-linked.ben`.

They are inputs only: the gate compares the working-tree tools against a
baseline revision's tools on them, so no expected outputs are stored.
