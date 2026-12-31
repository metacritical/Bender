# Building, installing, and embedding Bender

The source is on [GitHub](https://github.com/metacritical/Bender). These
AI-authored instructions start with macOS; the commands below build from
source rather than downloading a prebuilt compiler.

## Install on macOS

Install Apple's command-line tools with `xcode-select --install` if you
don't already have Xcode or the command-line tools. Wait for it to finish
before building.

### Homebrew

```sh
brew tap metacritical/bender https://github.com/metacritical/Bender.git
brew install metacritical/bender/bender
bender --version
```

If Homebrew asks you to trust the formula, run
`brew trust --formula metacritical/bender/bender` and retry the install.

The tap is hosted in the [Bender repository](https://github.com/metacritical/Bender/tree/master/Formula).
It builds a pinned release from source for your Mac; there is no Homebrew
bottle. To update, run `brew update` then
`brew upgrade metacritical/bender/bender`. To remove it, run
`brew uninstall metacritical/bender/bender`. To build the development branch
instead, use `brew install --HEAD metacritical/bender/bender`.

### Without Homebrew

```sh
git clone https://github.com/metacritical/Bender.git
cd Bender
sh scripts/install-macos.sh
export PATH="$HOME/.local/bin:$PATH"
bender --version
```

No `sudo` is needed. To keep Bender in its own directory, pass an absolute
prefix such as `sh scripts/install-macos.sh "$HOME/.local/bender"` and add
that prefix's `bin` directory to `PATH`. Add the `export` line to your shell
startup file (for example `~/.zshrc`) to keep it in future terminals.
The script builds the checked-out **commit**, ignoring uncommitted files.
To install the first release specifically, clone with `--branch v1.0.0`,
or check out `v1.0.0` before running the script.
To update a clean checkout, run `git pull --ff-only` and rerun the script
with the same prefix.

### Verify the compiler

```sh
bender -e '(print (+ 2 3))'
printf '(print (+ 2 3))\n' > hello.ben
bender --aot hello.ben --native --no-auto-pgo -o hello
./hello
```

Both invocations print `5`. If `bender` isn't found, check `PATH`; if native
compilation fails to find a C compiler or SDK, check `xcode-select -p`.

For prebuilt macOS archives and authoring your own tap, see [Bender releases
and packaging](releasing.md).

## What the compiler binary contains

`build/bender` includes the CLI, compiler, bytecode VM, core image and
the runtime features selected at build time. A working development
installation also supplies the build tools written in Bender, headers,
runtime archives and library modules. Keep the installation tree together.
`CC` selects an external compiler driver; the target needs headers,
libraries and a compatible linker even when Bender emits ARM64 objects.

An AI-run size check at `9b0f2b94d` measured the following ARM64 executables.
The Make build defaults to `-O2 -g`. Installation strips a copy with
`strip -x -S` on these systems. One MiB is 1,048,576 bytes.

| Host | Build tree CLI | Stripped CLI | Bytes after stripping |
|---|---:|---:|---:|
| macOS, Apple Clang | 5.70 MiB | 5.34 MiB | 5,604,344 |
| Linux, GCC 12.2 | 22.30 MiB | 4.50 MiB | 4,717,776 |

The difference includes how each toolchain stores debug information.
These numbers exclude the rest of the installation. For a local check,
run `make all`, then compare a copy without changing the original:

```sh
dir=$(mktemp -d)
cp build/bender "$dir/bender"
strip -x -S "$dir/bender"
wc -c build/bender "$dir/bender"
"$dir/bender" -v
```

## Arguments to a standalone program

A compiled executable passes just the user arguments to a top-level
`main`. For example, with `(defn main [name] (print name))` in `greet.ben`,
`bender build greet.ben -o greet` followed by `./greet Ada` prints `Ada`.
Calling `./greet` or `./greet Ada Lin` reports an arity mismatch on standard
error and exits with status 1. This applies to development, release and
production images. The source CLI includes the script path as the first
argument to `main`. For a script that accepts both forms, see the
[variadic replay example](../test/fixtures/spec-permutation-replay.ben).

Run `make NATIVE_EXECUTORS=1 test-build-profiles` from the repository root
with Python 3 and a native C toolchain to check all three profiles.

## Using LLVM LLD for application builds

**The host linker is sufficient.** To choose a different linker for one
build, keep Clang as the compiler driver and ask it to invoke LLVM's
[LLD](https://lld.llvm.org/). Clang still compiles the launcher, frame
adapters and generated C, even with [direct ARM64 AOT](compiler.md#how-direct-aot-links-an-executable).
Keep the target SDK, Bender headers, runtime archive and system libraries
available. Installing LLD alone cannot compile an application.

### Use an installed linker

On macOS use the [Mach-O driver](https://lld.llvm.org/MachO/index.html)
`ld64.lld`. On Linux the ELF driver is `ld.lld`. Bender treats `CC` as
one executable name. This example uses a temporary wrapper so only the
requested builds change linkers. Run it from a native-executors checkout
on Apple Silicon with Homebrew `lld@22` installed. For another installation,
set `LLD` to its absolute `ld64.lld` path.

```sh
export LLD="$(brew --prefix lld@22)/bin/ld64.lld"
work=$(mktemp -d)
cat > "$work/clang-lld" <<'EOF'
#!/bin/sh
exec /usr/bin/clang -v -fuse-ld=lld --ld-path="$LLD" "$@"
EOF
chmod +x "$work/clang-lld"
src=bench/aot-loops/loops.ben
build/bender --no-jit "$src" 32768 2 > "$work/reference"
for backend in c direct; do
  CC="$work/clang-lld" build/bender build "$src" --production \
    --backend "$backend" --no-jit --no-pgo --no-incremental -o "$work/$backend"
  "$work/$backend" 32768 2 > "$work/$backend.out"
  cmp "$work/reference" "$work/$backend.out"
done
```

Look for `ld64.lld` in Clang's verbose link command. In an AI-run check
on macOS ARM64 with Apple Clang 21 and LLD 22.1.8, both executables
matched the VM byte for byte. The direct link included `native-arm64.o`
with three bodies. `otool -L` showed only system dependencies for both
executables. The build tools stay on the build machine. This example
uses `--no-incremental` because [linked-image reuse](compiler.md#what-gets-reused-on-the-next-build)
has a narrower toolchain requirement.

For the lower-level `--aot --native` command, pass
`--ldflags "-fuse-ld=lld --ld-path=$LLD"` with a path free of spaces.
This option belongs to `--aot`. For `bender build`, use the wrapper above.

### Shipping a linker with Bender

A distribution could include a versioned LLD beside Bender and select
it with a private driver. The current package uses the host toolchain.
Preserve the platform driver names, required shared libraries and license
notices. For example, the tested Homebrew `ld64.lld` depends on several
LLD libraries and `libLLVM`. Copying just that executable would leave
those dependencies unresolved on a clean Mac. Test the package on a
machine without Homebrew. A self-contained build toolchain would also
need a C compiler and access to compatible target headers and libraries.

## Experimental libtcc builds

The [architecture diagram](architecture.md#how-an-application-reaches-machine-code)
shows both uses of this driver: compiling generated C alone, or compiling
the supporting C and linking it with Bender's direct ARM64 object.

An AI-run prototype at `9b0f2b94d` used TinyCC
[`79ba990875c3`](https://github.com/TinyCC/tinycc/commit/79ba990875c3c316f8cd06672896063e38f40887)
to compile C translation units and link executable files. The driver
and target adaptations are experimental and **do not ship with Bender**.
Use the host toolchain for normal builds. The separately supported
[TinyCC JIT](jit.md#build-time-and-runtime) compiles small functions in
memory after the application starts.

* **Linux ARM64:** the linker accepted Bender's ELF object. The normal
  archive needed outline atomics and TLS relocations the linker could
  not handle. A GCC-prepared archive with local-exec TLS and inline
  atomics, plus support for `R_AARCH64_TLSLE_ADD_TPREL_LO12_NC` in
  libtcc, allowed an isolated build. A custom `CC` driver linked the
  runtime into the program. The direct path also needed explicit TinyCC
  admission in the generated adapter. Both images used the system
  loader, libc and libm. GCC ran during tool preparation only.
* **macOS ARM64:** the linker wrote Mach-O executables but rejected
  Bender's Mach-O object. A modified writer emitted identical instruction
  bytes in ELF with Darwin symbol names. The prototype used SDK headers,
  `libSystem.tbd`, a Bender dylib, target macro and thread-local counter
  adaptations, and separate ad hoc signing. This leaves SDK independence,
  static runtime linkage and Darwin unwind support open.

For the [three numerical kernels](benchmarks.md#arm64-code-generation),
three isolated Linux `bender build` runs per mode gave median **build
times** of 179 ms for generated C and 263 ms for direct ARM64. The files
were 4,525,249 and 4,532,545 bytes respectively. These times include
Bender analysis, C compilation and linking, and exclude running the
program. See [execution and recovery checks](benchmark-performance.md#what-the-linker-experiment-tested).

## GNU make

On macOS or a Unix-like system with a C toolchain and GNU make:

```sh
make
make test
make repl
make install
```

Use `gmake` where the default `make` is not GNU make (for example, FreeBSD)
and `make CC=gcc-x86` where 32-bit Haiku needs that compiler. On Alpine,
install `make gcc musl-dev git` before building. If you link statically on
musl, runtime plugin loading and the FFI are unavailable. `make help` lists
the common targets. Change `PREFIX` for a custom install location and use
`DESTDIR` for staging a package.

### Optional self-specialized compiler

After `make all`, run `make wpo-stage2` to build `build/bender-stage2`
alongside the reference `build/bender`. Run `make test-wpo-stage2` to
check native execution and bytecode fallback. See the
[compiler architecture and bootstrap diagrams](compiler.md#how-bender-compiles-part-of-its-own-optimizer).

## Meson

From the repository root, with Meson, Ninja, and a C compiler:

```sh
meson setup build-meson --buildtype release --optimization 2
meson compile -C build-meson
meson install -C build-meson
```

Use a separate build directory rather than sharing Make's `build/`.

## Lane startup and shutdown checks

On native Linux and macOS, `make test` runs the AI-authored pipe
saturation checks with the ordinary event-loop runtime. To repeat them
alone, run `make clean` followed by `make test-lane-overflow` with a
POSIX C compiler and Python 3. Each child has a 12-second watchdog.
The shutdown case closes a channel while a worker's pipe is full.
Only the live reader may resume from that close. A reader already
waiting on another channel must receive its own release. After worker
exit, a second channel must still deliver a newly sent value.

The AI-authored ownership test requires a POSIX C compiler, Python 3
and an event-loop build with the thread creation test hooks enabled.
Run in a disposable checkout:

```sh
make clean
make CFLAGS="-O2 -DBENDER_CALLPROF -DBENDER_CALLPROF_TEST" test-lane-ownership
make clean
make test-lane-stop
make test-fork-signals
make test-ev-selfpipe-saturation
```

The first test injects startup failures and checks that explicit VM
teardown waits for a detached worker. The second uses a fresh process
for each spawn batch size and requires clean exit. A worker still running
after the stop grace period retains its lane ID until the owner processes
its exit. Starting a pool during this interval raises `still stopping`.
The ownership fixture also checks that a full pipe cannot block shutdown,
and that continuous reposting on either path still lets the other run.
The fork test requires POSIX signals and `fork`. It checks both wake
backends with a 65,537-event burst so the final callback must wake the
loop even when it is alone in the queue.
The POSIX saturation test expects a child to abort promptly when the
signal-safe public poster fills its own pipe. Only a different VM can
drain the pipe while the caller waits, so only foreign posts retry. Internal
callbacks use the overflow queue and must complete without aborting.

On macOS arm64 with Apple Clang, separately exercise rebinding during
explicit teardown and restoration after a failed teardown:

```sh
make clean
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-lane-jit-teardown
```

## Minimal runtime

On a POSIX host with Meson, Ninja, Python 3 and a C compiler, run
`make test-minimal-runtime`. This uses a fresh build directory and tests
collection, serialization, long loops and matrix multiplication in the
single-threaded configuration without an event loop. The Windows Minimal
job runs the same AI-authored fixture with MSVC.

## Windows

Use a Visual Studio Developer Command Prompt with the C++ build tools.
Run `build_win` and then `build_win test`. Installer packaging via
`build_win dist` also requires WiX 3.14.
The bare checkout binary can find the repository's source libraries with
`bender.exe -m lib script.ben`.

The AI-authored atomic publication test runs under both x64 and x86 MSVC
tools. From the corresponding Developer Command Prompt, run
`cl /nologo /std:c11 /O2 /W3 /Isrc\include /Isrc\conf test\c\msvc-atomics.c`
and `msvc-atomics.exe`. The x86 job exercises the atomic primitives only;
the Windows runtime still needs the x64 fiber context.

## Embedding

The Make build generates `build/c/bender.c`. Use it with the patched public
header `build/bender.h` or link the built Bender library into a C host. Use
a C99-capable toolchain and the platform link flags from the build; Unix
builds typically link the math library and dynamic loader. The runtime may
also link platform frameworks depending on the selected features.
The [Janet embedding guide](https://janet-lang.org/capi/embedding.html) describes
the upstream model; use Bender's `bender_*` API and headers for this fork.

## Rebuild the printable reference

The [Markdown cheat sheet](bender-cheatsheet.md) is the source of the
two-page PDF at `docs/bender-cheatsheet.pdf`. It uses the same syntax colors as
the documentation site. The optional PDF build needs Bender, Pandoc 3.12+,
and WeasyPrint 65+:

```sh
make cheatsheet
```

On macOS with Swift and PDFKit, `make test-cheatsheet` regenerates a scratch PDF
and checks the page count and syntax colors.
Markdown examples are checked by `test/suite-quickstart-docs.ben` as part
of `make test`; that test does not require Pandoc or WeasyPrint.

## Documentation site

Compiler diagrams use local SVGs with text labels and a full-size link.
Edit the rows and connections in `tools/compiler-diagrams.py`, then run
`python3 tools/compiler-diagrams.py` and commit the generated
`docs/compiler/flow-*.svg` files with the change. Use
`python3 tools/compiler-diagrams.py --check` to detect stale figures.
The site needs no JavaScript diagram renderer or external image service.

`make docs DOCS_OUT=build/site` builds the
[Bender documentation site](https://selfdotsend.com/Bender/) locally.
`make test-bender-doc` verifies pages, links, search, and downloads.
Use language tags for code fences (`bender`, `c`, `sh`, `javascript` or
`js`, for example). JavaScript template literals are highlighted as a
single string, including any interpolation. Use `console`
for a transcript with `$` and Bender REPL prompts, and `text` for raw logs
or diagrams that should not be tokenized. Source and result panes, the API
reference, and the printable cheat sheet share the same syntax palette.
The [Documentation workflow](../.github/workflows/docs.yml) builds Stage 1
and runs the documentation suite on pushes to `metacritical/Bender`'s `master`. It deploys
`build/site` only if the tested commit is still current. The site can reflect
changes newer than the latest compiler release. Source links point to the
commit used for the build.
The deployed site uses existing benchmark reports and the checked-in PDF:
publishing the docs does not rerun benchmarks or rebuild the PDF.
