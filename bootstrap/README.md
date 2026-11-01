# Bootstrap seed

This directory freezes **stage 0** of the self-hosting effort: the
C-built compiler that can compile Bender source, including a future
Bender-written compiler.

## The chain

```
src/core/*.c + src/boot/boot.c
        │  cc -DBENDER_BOOTSTRAP -O0          (BOOT_CFLAGS)
        ▼
   build/bender_boot        native host binary
        │                   C compiler + VM, no core image;
        │                   bender_core_env is built from C primitives
        │                   (bender_quick_asm) instead of an image
        │
        │  reads src/boot/boot.ben and runs it
        ▼
   build/c/bender.c         amalgam of src/core/*.c + marshalled core image
        │  cc -O2                              (BUILD_CFLAGS)
        ▼
   build/bender             native host binary
                            C compiler + VM + embedded core image
```

`bender_boot` is **not** a general CLI. Its `main` is `src/boot/boot.c`,
which chdirs to `argv[1]`, reads `src/boot/boot.ben`, runs it, and
prints the amalgamation to stdout. Use `build/bender` to compile
ordinary Bender files.

Neither binary runs on the Bender VM. Both are native host executables
that *contain* the VM.

## What this seed is for

The seed lets us move the compiler itself into Bender without losing the
ability to rebuild. The intended chain:

```
stage 0: build/bender (C compiler)    compiles compiler.ben
stage 1: compiler.ben (bytecode)      compiles compiler.ben
stage 2: compiler.ben (bytecode)      compiles compiler.ben
```

Stage 1 and stage 2 must agree before any C is removed.

## Rebuild and verify

```sh
./bootstrap/build-seed.sh     # clean rebuild, records bootstrap/seed.sha256
./bootstrap/verify.sh         # checks the version stamp and checksums
```

`seed.sha256` is machine- and compiler-specific. A mismatch on another
host means "different toolchain", not necessarily "wrong seed"; the
version stamp and the smoke test are the portable checks.

The seed **source** commit is pinned in `bootstrap/SEED_VERSION`
(`884daa74`). It is deliberately not taken from `HEAD`: the milestone
commit adds these notes and scripts, so `HEAD` is not the source state
the binary was built from.

## Milestone

`bootstrap-seed-v1` marks the commit where this chain was frozen. The
companion design note is `docs/internals/self-hosting.md`.
