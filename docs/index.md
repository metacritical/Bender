# Bender

**Bender** is a dynamic Lisp with a bytecode VM, an ahead-of-time compiler
and a guarded JIT on supported hosts. Develop in the REPL, describe a
function's behavior with a Spec, and build a standalone executable from
the same `.ben` source. These guides track the development branch. Packaged
releases may have a different feature set.

The [compiler executable](building.md#what-the-compiler-binary-contains)
includes the VM and core image. Build modules,
runtime archives and external toolchains are separate.

Try `(transduce (dedupe) + 0 [1 1 2])` in a fresh REPL. It returns `3`.
The [built-in core](clj-core.md) supplies these names automatically.
Existing qualified calls like `array/push` remain available.

`make docs` runs `bender doc` and then `tools/book-site.py`, which assembles
the [ML Book](b2l.md) from the chapter sources and offline readings. The built-in
API reference reads metadata from the live core environment. The importable
library pages describe the qualified public exports.
Pankaj Doharey maintains this one-developer, AI-assisted fork of
[Janet](https://janet-lang.org), created by Calvin Rose. The documentation
tool and guides are AI-authored under the maintainer's direction.

## Start here

- [Getting started](getting-started.md): build Bender, run a script, use the
  REPL, compile to a standalone executable.
- [Ways of the Bender](ways-of-the-bender.md): build and test a temperature
  report in twelve lessons.
- [Five ML tutorials](ml-tutorials.md): work with tensors, differentiate a
  loss, fit a calibration line and train classifiers on the CPU.
- [Bender cheat sheet](bender-cheatsheet.md): syntax, portable core, deployment,
  and numeric libraries at a glance.
- [Clojure-style forms](clojure-style.md) and [core collections](clj-core.md):
  shared reader syntax, `recur`, lazy sequences, and transducers.
- [Modules, namespaces, and calls](module-namespaces.md): dotted library names,
  file imports, and slash-qualified bindings.
- [Executable specifications](clj-spec.md): validate data, generate arguments,
  shrink failures and compare a saved case across VM, AOT and WPO.
- [State-machine tests](spec-stateful.md): compare sequences of operations
  against a model and keep the shortest failing sequence found.
- [Compiler and runtime architecture](architecture.md): what can run as
  native code and how execution returns to the VM.
- [Tensors and machine learning](ml.md): public namespaces and device support.
- [Design principles](design-principles.md): what the project optimises for.
- Search any function, macro or special form with the box above (press `/`),
  or open [all names](names.html).

## Hello, world

```bender
(defn greet
  "Return a greeting for `who`."
  [who]
  (string "Hello, " who "!"))

(print (greet "world"))
```

Run it with `bender hello.ben`. Compile it to a standalone program with
`bender build hello.ben -o hello`. The [release profile](compiler.md#run-a-script-or-build-an-executable)
compiles eligible code through C and retains the VM for dynamic code.
For more whole-program analysis use `bender build hello.ben --production`.
The [architecture guide](architecture.md#who-generates-the-instructions)
shows when the host compiler selects instructions and when Bender emits
an ARM64 object. Both shipping paths require a host toolchain. The
[third route](architecture.md#four-application-builds) uses a prototype
libtcc driver to compile C and link either kind of application.

## Documenting your own code

`bender doc` also works on your projects, in the manner of rdoc: point it at
files or directories and it publishes a module page per file, using the
leading comment block as the module description and docstrings (or the
comment block above a definition) as item docs.

```sh
bender doc src/ -o site        # public definitions only
bender doc src/ --all -o site  # include defn- / def- items
```

Back-quoted names inside docstrings, such as `map`, link to their entries.

## Performance

The [application benchmarks](benchmarks.md) compare production Bender
with optimized Rust and C at two input sizes. An earlier run also covers
Common Lisp and Ruby. The [million-hop trampoline wave](benchmarks.md#million-hop-trampoline-wave)
reports construction, handoff and process time for Bender, Rust/Tokio,
Go and Erlang. The [compiler experiments](benchmarks.md#compiler-experiments)
compare opt-in settings with the defaults on the same revision.
The tables mark algorithm differences and show
which programs can be ranked together. See [architecture](architecture.md)
for the path from source to machine code and
[compiler size](building.md#what-the-compiler-binary-contains) for packaging.
