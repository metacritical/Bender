# Reading a WPO diagnostic

AI-authored Phase 1 tooling. From a host build (`make -j4 all`):

```sh
./build/bender tools/wpo/driver.ben bench/benchmarksgame/nbody-tvec.ben bench/benchmarksgame/fasta.ben
```

Use trusted, self-contained Bender files. The driver compiles the forms as one
`do` in a fresh environment at optimization level 1. It never calls the resulting
thunk. Compile-time macros can execute. This is a diagnostic entry point, separate
from the AOT loader's handling of imports and same-file macros. It neither writes
a profile nor changes the interpreter, JIT or native emission.

`path=root/0` identifies the first surviving child definition of the thunk.
Child indices refer to the compiled tree; a source edit can change their meaning.
`words` counts bytecode words, `reachable` counts reachable original PCs,
`edges` counts outgoing CFG edges from those PCs, and `slots` is the frame size.
`values` and `phis` count SSA values and joins. `reads` counts explicit slot uses
at reachable instructions. These counts describe static code, not execution
frequency or speed. No value identity proves object contents are unchanged.

`refused=captured-frame` means a closure can access the parent's slots. The
parent receives no SSA result. Its children are analyzed independently.
Resource budget refusals are also reported; malformed bytecode raises an error.

`report/walk-unit` accepts disassembly and a unit identity from the caller, so tools
that already compiled a program can avoid repeating expansion. The standalone
driver supplies no dependency manifest. Its site keys must not authorize
cross-build reuse. Persistent profile matching must also validate dependencies,
compiler options, bytecode and profile compatibility before accepting evidence.

## Checks

Run `make test` for ordinary suites. On a native-executor host with a C compiler,
`make test-wpo-parity` compares the two Phase 0 programs across VM, native and
forced fallback. `make test-install-aot` exercises the installed tools in a
temporary prefix and compares an installed report with the checkout driver.
`python3 test/meson-aot-manifest.py` checks Make and Meson tool lists.
