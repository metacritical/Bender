# Getting started

This guide takes you from a source checkout to a compiled executable.

## Build

Bender builds with a C compiler and GNU make on macOS and Unix-like systems:

```sh
make
make test
make install
```

`make help` lists the other targets. On Windows, use a Visual Studio command
prompt and run `build_win`, then `build_win test`. The README has per-platform
notes (Alpine, FreeBSD, Haiku, Meson and others).

## The REPL

Run `bender` with no arguments for a REPL with line editing and history.

```
$ bender
repl:1:> (+ 1 2 3)
6
repl:2:> (doc map)
```

`(doc name)` prints the same documentation this site shows, and
`(all-bindings)` lists every bound name.

## Run a script

Save this as `hello.ben`:

```bender
(defn greet
  "Return a greeting for `who`."
  [who]
  (string "Hello, " who "!"))

(print (greet "world"))
(print (->> (range 1 6) (map |(* $ $)) (reduce + 0)))
```

Then run `bender hello.ben`. It prints `Hello, world!` and `55`.

## Compile it

`--aot` compiles a script into a standalone executable:

```sh
bender --aot hello.ben -o hello
./hello
```

This embeds the compiled program in the VM. Adding `--native` also lowers code
the compiler can prove numeric to native C kernels; it uses `$CC` (or `cc`)
and the README recommends Clang for the best generated code:

```sh
bender --aot hello.ben --native -o hello
```

Profile-guided optimisation is opt-in: `--pgo ARGS` trains on a workload you
choose, and ordinary `bender app.ben` runs do not profile. See the README
sections "Why Bender" and "Benchmarks" for what is measured and how.

## Document your code

```sh
bender doc src/ -o site
```

writes a static HTML site to `site/`. Open `site/index.html` in a browser; it
needs no web server and no network access. Use `--all` to include private
definitions and `--source-url` to link each item to its source line. Run
`bender doc` with no paths to regenerate this site from the core environment.

## Next steps

- [Design principles](design-principles.md)
- [Records](records.md) and [typed vectors](typed-vectors.md)
- [Pipeline macros in `bender/thread`](bender-thread.md)
- [JIT backends and internals](jit.md)
