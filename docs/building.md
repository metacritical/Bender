# Building, installing, and embedding Bender

These AI-authored notes consolidate the platform instructions from the README.
Use a tagged release if you need a stable revision; `master` is the integration
branch.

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

## Meson

From the repository root, with Meson, Ninja, and a C compiler:

```sh
meson setup build-meson --buildtype release --optimization 2
meson compile -C build-meson
meson install -C build-meson
```

Use a separate build directory rather than sharing Make's `build/`.

## Windows

Use a Visual Studio Developer Command Prompt with the C++ build tools.
Run `build_win` and then `build_win test`. Installer packaging via
`build_win dist` also requires WiX 3.14.
The bare checkout binary can find the repository's source libraries with
`bender.exe -m lib script.ben`.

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
two-page PDF at `docs/bender-cheatsheet.pdf`. The PDF build is optional and needs
Pandoc 3.12+ and WeasyPrint 65+:

```sh
make cheatsheet
```

Markdown examples are checked by `test/suite-quickstart-docs.ben` as part
of `make test`; that test does not require Pandoc or WeasyPrint.

## Documentation site

`make docs DOCS_OUT=build/site` builds the
[Bender documentation site](https://selfdotsend.com/Bender/) locally.
`make test-bender-doc` verifies pages, links, search, and downloads.
GitHub Pages publishes the generated `build/site` from the `master` workflow.
The deployed site uses existing benchmark reports and the checked-in PDF:
publishing the docs does not rerun benchmarks or rebuild the PDF.
