# Getting started

Bender began as a fork of [Janet](https://janet-lang.org), a Lisp created by
Calvin Rose. It has since evolved into a Clojure dialect with its own
compiler and virtual machine. Today, Bender’s syntax and core library
more closely resemble those of Clojure than those of Janet.

If you know Clojure, you’ll recognize [destructuring](clojure-style.md#destructuring),
[threading macros](bender-thread.md) and [transducers](clj-core.md).
Some operations behave differently in Bender. For example, `map`
processes an array eagerly. Use `clj/map` from `bender.clj.core` when
you want a lazy sequence.

This guide walks you through installing Bender, trying expressions in
the REPL and compiling your first program. For a longer project with
exercises, follow [Ways of the Bender](ways-of-the-bender.md).
<!-- Language positioning directed by Pankaj Doharey. Text AI-authored by OpenAI GPT-6.3 Astra. -->

## Install

On a Mac, see [Install on macOS](building.md#install-on-macos) for Homebrew
and a no-sudo installer. The [build guide](building.md) also covers manual
Make, Meson, and Windows builds. Run `bender --version` to verify the install.
The guides follow the development branch. For the latest Spec tester and
compiler options, build from [the source checkout](https://github.com/metacritical/Bender#build-and-run).

## The REPL

Run `bender` with no arguments for a REPL with line editing and history.

```console
$ bender
repl:1:> (+ 1 2 3)
6
repl:2:> (doc map)
```

`(doc name)` prints the same documentation this site shows, and
`(all-bindings)` lists every bound name.

Try `(nth [10 20] 1)` for `20`, then `(read-string "(+ 1 2)")` to
read an expression without running it. Both are [built-in core
helpers](clojure-style.md). For alternate lazy sequence behavior,
see [qualified imports](module-namespaces.md).

### Terminal editing

On a supported interactive terminal the REPL highlights forms, numbers,
keywords, strings, delimiters, reader prefixes and comments as you type. Try
`(def point [:x 12 :y 8]) ; coordinates`. Highlighting covers the current
line; history and the evaluator receive the original bytes. Use `bender -n`
or set `NO_COLOR=1` for plain text. Pipes, redirected streams, `TERM=dumb`
and subprocess capture stay plain even with `-N`. Windows requires a console
with virtual terminal processing for the colored editor. On POSIX, run
`make test-repl-syntax` with Python 3 to check the editor and pipe behavior.
<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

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

## 1. Starting out

Bender is a calculator until you give it something to remember, so start
there. Type an expression, press enter, and the REPL prints the value. Every
form is an expression, including the arithmetic.

```bender
repl:1:> (+ 1 2 3)
6
repl:2:> (* 6 7)
42
repl:3:> (string "Hello, " "Bender" "!")
"Hello, Bender!"
```

Strings are byte strings, so `length` counts bytes. Calls always put the
function first: `(+ 1 2)` is a call, not an infix sum.

> NOTE: `(:k m)` is a method call in Bender, not a lookup. Chapter 6 shows the
> lookup forms.

## 2. Data

Bender has four collection types you will use every day. Tuples and structs are
immutable, and arrays and tables are mutable. Keywords are the names that keys
are usually written with.

- Tuples, written `[1 2 3]`, are immutable sequences.
- Arrays, written `@[1 2 3]`, are mutable sequences.
- Structs, written `{:name "Ada"}`, are immutable maps.
- Tables, written `@{:name "Ada"}`, are mutable maps.
- Keywords such as `:admin` name a value and evaluate to themselves.

```bender
repl:1:> [1 2 3]
[1 2 3]
repl:2:> (conj [1 2] 3)
[1 2 3]
repl:3:> (let [xs @[1 2]] (array/push xs 3) xs)
@[1 2 3]
repl:4:> {:name "Ada" :role :admin}
{:name "Ada" :role :admin}
```

The first two lines show something important: `conj` on a tuple returns a new
tuple and leaves the old one as it was. Mutable values change only when you ask
them to, with a function whose name says so.

> WARNING: a table or array you pass into a function can be changed there. When
> you want a copy, build one (`table/clone`, `array/slice`) or use the immutable
> forms (`assoc`, `adjust`) on structs.

## 3. Functions and destructuring

A function is `defn` with a name, an optional docstring and a parameter
vector. Parameters can be destructured, so a function can take the shape of its
argument apart on the way in.

```bender
repl:1:> (defn greeting
  "Greet someone, politely by default."
  ([name] (greeting name "hello"))
  ([name word] (string word ", " name "!")))
repl:2:> (greeting "Ada")
"hello, Ada!"
repl:3:> (defn describe [{:name name :role role}] (string name " is " role))
repl:4:> (describe {:name "Ada" :role "admin"})
"Ada is admin"
repl:5:> (let [[first-item & more] [10 20 30]] more)
[20 30]
```

A function with several arities is one `defn`, not several. Calls are routed on
the number of arguments, so `(greeting "Ada")` and `(greeting "Ada" "hi")` reach
different clauses.

## 4. Sequences and threading

The sequence functions take a function and a collection. `map` and `filter`
return arrays, and `reduce` folds a collection into one value. Threading macros
let you read a pipeline from top to bottom instead of inside out.

```bender
repl:1:> (map |(* $ 10) [1 2 3])
@[10 20 30]
repl:2:> (filter even? [1 2 3 4 5 6])
@[2 4 6]
repl:3:> (reduce + 0 [1 2 3 4])
10
repl:4:> (->> [1 2 3 4 5 6] (filter even?) (map |(* $ $)) (reduce + 0))
56
repl:5:> (-> {:name "Ada"} (assoc :role :admin) (get :role))
:admin
```

`->` puts each result in the first argument of the next form. `->>` puts it in
the last, which is the right place for `map`, `filter` and `reduce`. The
`|(...)` form is a short anonymous function, and `$` is its argument.

## 5. Tail calls and recur

<!-- Tail-call explanation and example AI-authored by OpenAI GPT-6.3 Astra. -->

Bender has **proper tail calls**. A call is in tail position when the
function returns its result directly. Here the last branch of `if` returns
the result of `countdown`, so each step reuses the current stack frame:

```bender
repl:1:> (defn countdown [n]
  (if (= n 0)
    :liftoff
    (countdown (- n 1))))
repl:2:> (countdown 100000)
:liftoff
```

The same rule works when two functions call each other. In
`(print (countdown n))`, the caller still has to print the result after
`countdown` returns, so the inner call needs another frame.

For Clojure compatibility you can write `(recur (- n 1))` here. This
optional form checks tail position and the number of arguments at compile
time. Use an ordinary call for mutual recursion or a variadic function.
See [tail calls and `recur`](clojure-style.md#tail-calls-and-recur).

## 6. Maps the Clojure way

Look up a key with `get` or by calling the map: `(get m :k)` and `(m :k)` are
the same lookup. `assoc` and `dissoc` return new maps. `adjust` takes a function
and returns a new map with that key changed, and `adjust-in` does the same at a
path.

```bender
repl:1:> (def user {:name "Ada" :visits 2})
repl:2:> (assoc user :role :admin)
{:name "Ada" :role :admin :visits 2}
repl:3:> (adjust user :visits inc)
{:name "Ada" :visits 3}
repl:4:> (user :visits)
2
repl:5:> (adjust-in {:stats {:views 9}} [:stats :views] inc)
{:stats {:views 10}}
```

`user` still has two visits after the `adjust`, because the original is never
changed.

> NOTE: `update` and `update-in` are different in Bender. They mutate the table
> they are given. Use them for counters you own, and `adjust` for values you
> share.

## 7. Fibers and the event loop

A fiber is a coroutine. It runs until it calls `yield`, gives a value to the
caller, and waits to be resumed. The event loop, `ev/`, runs tasks that wait on
each other through channels.

```bender
repl:1:> (def counter (fiber/new (fn [] (yield 1) (yield 2) :done)))
repl:2:> [(resume counter) (resume counter) (resume counter)]
[1 2 :done]
repl:3:> (def inbox (ev/chan 2))
repl:4:> (ev/go (fn [] (ev/give inbox "ping")))
repl:5:> (ev/take inbox)
"ping"
```

`ev/go` starts a task. `ev/take` waits until a value arrives, which is why the
task was started before the take.

> TIP: when a result depends on timing, read from channels in a fixed order
> rather than printing from each task.

## Check a property

From a checkout, set `BENDER_PATH="$PWD/lib"` when running the example.
The tester can generate arguments from a Spec and check what the function
does with them:

```bender
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(def inputs (s/tuple (t/integers -10 10)))
(def report (t/check inc inputs :ret int?
               :property (fn [[x] y] (= (- y x) 1))))
(print (report :tested))
(assert (report :pass?))
```

The range is inclusive, so the check visits 21 inputs. Replace `inc` with
`dec` and inspect `(report :failure)` to see a counterexample.
[Executable specifications](clj-spec.md) covers sampling and replay.

## Compile it

Use `build` to compile a standalone executable with `$CC` (or `cc`).
Install the [host development tools](building.md#install-on-macos)
on the build machine. The generated program includes the Bender runtime;
keep any external libraries and data your application needs available.

```sh
bender build hello.ben
./hello
```

The default release build compiles eligible code ahead of time and keeps
the interpreter available for dynamic code. Choose a different profile
when you want a bytecode image or additional experimental optimization:

```sh
bender build hello.ben --dev -o hello-dev
bender build hello.ben --production -o hello-prod
```

The default native backend is `c`. The [direct ARM64 experiment](compiler.md#how-direct-aot-links-an-executable)
still uses a C compiler for the launcher. A program as small as this
greeting can build successfully with zero direct bodies.

On supported hosts, the JIT can compile hot bytecode at runtime in all
three profiles. Add `--no-jit` to omit it. For source execution, use
`bender --no-jit hello.ben`. See [build profiles](compiler.md#run-a-script-or-build-an-executable)
for overrides and [Benchmarks](benchmarks.md) for measurement details.

## Document your code

```sh
bender doc src/ -o site
```

writes a static HTML site to `site/`. Open `site/index.html` in a browser; it
needs no web server and no network access. Use `--all` to include private
definitions and `--source-url` to link each item to its source line. Run
`bender doc` with no paths to regenerate this site from the core environment.

## Next steps

- [Five machine learning tutorials](ml-tutorials.md)
- [Design principles](design-principles.md)
- [Cheat sheet](bender-cheatsheet.md), [portable core](clj-core.md), and [tensors and ML](ml.md)
- [Records](records.md) and [typed vectors](typed-vectors.md)
- [Modules, namespaces, and calls](module-namespaces.md)
- [Threading values through a pipeline](bender-thread.md)
- [JIT backends and internals](jit.md)
