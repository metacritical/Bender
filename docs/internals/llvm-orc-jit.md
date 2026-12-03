# LLVM ORC leaf backend — research branch

AI-authored, separate from the default ARM64 encoder and from TinyCC. This
branch adds an explicit AOT selector. It builds LLVM IR directly with the
LLVM C API from the same bounded numeric-leaf proof, verifies the IR, then
uses ORC LLJIT to materialize and execute it in process. It does not launch
Clang, call into libtcc, expose VM pointers or resolve guest host symbols.
The generated unit receives a numeric scratch array, as the C backends do.

```sh
make -j6 NATIVE_EXECUTORS=1
prefix="$(brew --prefix llvm)"
build/bender --aot test/fixtures/auto-jit.ben --native --no-auto-pgo \
    --jit=orc --jit-orc-prefix "$prefix" -o build/orc-app
BENDER_NO_PROFILE=1 BENDER_JIT_REPORT=1 build/orc-app
```

The image needs the matching `libLLVM.dylib` at runtime. On this branch it
is not a default and is not intended for restricted platforms. AOT still
wins. No more than eight plans can be published; retained ORC instances own
their memory until process exit. Errors refuse the plan and preserve VM
execution. No general code-replacement, OSR, or optimization parity claim.

Run `python3 -I test/jit-backends.py --orc-prefix "$prefix" --tinycc
/absolute/path/libtcc.a` for plain/native/PGO images, exact frame results,
hard-off control, and four worker routes. This branch exists to preserve a
working integration point for future LLVM work, not to add a shipping
dependency to `master`.

Verified against LLVM 23.1.7 on arm64 macOS: 2,146 exact whole-frame
comparisons after warm-up, actual native entries in three image build
modes and all four worker routes, and an unchanged hard-off path.
