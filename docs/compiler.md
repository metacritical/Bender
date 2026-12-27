# From Bender to C

Bender is a Lisp that compiles to C. That sentence is easy to say and easy to
doubt, so this chapter shows it. Each example below is a small Clojure-style
function on the left and, on the right, what it bends into: first the result
you get when you run it, then (press the **C** button above the right-hand
pane) the C code the native compiler really generates for it.

<!-- AI-authored. Every C excerpt on this page comes from the real tool; none
     is written by hand. Source: docs/compiler/showcase.ben. Command:
       build/bender --aot docs/compiler/showcase.ben --native -S -o /tmp/showcase
     which writes /tmp/showcase.c (the AOT image) and
     /tmp/showcase-native/native.c (the generated native code). Lines marked
     `/* ... */` in the excerpts replace whole lines of that file that were left
     out for length; no line is edited. Generated on arm64 macOS. -->

## How to read the panes

The left pane is ordinary Bender. The right pane has a small toggle: **Result**
is what the program prints, **C** is a piece of the C file the compiler wrote.
Without JavaScript both are shown, one under the other.

To make your own, build Bender and ask the AOT compiler to keep its C output:

```sh
build/bender --aot showcase.ben --native -S -o showcase
```

`--aot` compiles the script to an executable, `--native` adds the native tier,
and `-S` stops after writing C source instead of invoking the C compiler.
The generated native code lands in `showcase-native/native.c`.

> NOTE: The C is large because it carries bookkeeping that keeps native code
> and the bytecode VM interchangeable: a poll that lets other fibers run,
> guards that fall back to the VM, and counters. The excerpts below keep the
> lines that do the work and mark the rest with `/* ... */`.

## A numeric loop

A `while` loop that adds up the numbers below `n`.

```bend
(defn sum-to [n]
  (var acc 0)
  (var i 0)
  (while (< i n)
    (set acc (+ acc i))
    (set i (+ i 1)))
  acc)

(sum-to 100)
--- caption
a loop with two counters
--- result
4950
--- c
double nxn_ = bender_unwrap_number(s[0]), nxsum_ = bender_unwrap_number(s[1]), nxi_ = bender_unwrap_number(s[2]);
/* ... range guard: otherwise fall back to the VM ... */
while (1) {
  int nxcondition_ = nxi_ < nxn_;
  /* ... */
  NX_RETIRE(2); NX_RETIRE(3);
  if (!nxcondition_) break;
  nxsum_ += nxi_; NX_RETIRE(4);
  /* ... */
  nxi_ += 1.0; NX_RETIRE(5);
  /* ... */
  NX_TICK(); NX_TICK(); NX_TICK(); NX_EDGE();
  if (bender_native_poll(1)) {
    s[1] = bender_wrap_number(nxsum_); s[2] = bender_wrap_number(nxi_);
    s[3] = bender_wrap_true(); NX_EXIT(6,BENDER_NATIVE_INTERRUPT);
  }
  /* ... */
}
--- c-label
C (generated)
--- note
The three variables become C doubles and the loop is a C while. The poll lets the scheduler interrupt a long loop.
```

What you are looking at is a generated *frame executor*: C code that runs one
function's bytecode with the numbers kept in C variables instead of boxed
values. The statement `nxsum_ += nxi_;` is `(set acc (+ acc i))`, and
`nxi_ += 1.0;` is `(set i (+ i 1))`. Before the loop starts the executor checks
that its inputs are numbers in a range it can prove safe, and falls back to the
VM otherwise, so a huge `n` still gives the right answer, just not at C speed.

## A record field access

`defrecord` gives a type with named fields in a fixed layout (see
[Records](records.md)). Reading a field with `(p :x)` inside a loop stays in
native code.

```bend
(defrecord Point [x :f64 y :f64])

(defn sum-x [p n]
  (var acc 0)
  (var i 0)
  (while (< i n)
    (set acc (+ acc (p :x)))
    (set i (+ i 1)))
  acc)

(sum-x (Point 1.5 2) 10)
--- caption
add a record's :x field ten times
--- result
15
--- c
  Bender nxargv_[1]; nxargv_[0] = d->constants[0];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  /* ... function, cfunction, struct and table cases ... */
  case BENDER_ABSTRACT: {
    Bender nxrc_; if (nxargc_ == 1 && (bender_record_native_get(nxcallee_, nxargv_[0], &nxrc_))) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxrc_; f->stacktop = f->stackstart; goto L5; }
    break; }
--- c-label
C (generated)
--- note
(p :x) is a call whose callee is the record, so the generated code switches on the callee's type. A record is an abstract object, and bender_record_native_get reads the field.
```

`d->constants[0]` is the keyword `:x`. If `p` turns out not to be a record, the
`break` leaves the switch and the VM handles the call the ordinary way, so the
code works for tables and structs too.

> NOTE: Numeric record fields such as `:f64` are still boxed when they are
> read: the records guide lists unboxed field access in native kernels as
> planned work.

## A self-recursive function

The textbook definition of Fibonacci calls itself twice.

```bend
(defn fib [n]
  (if (< n 2)
    n
    (+ (fib (- n 1)) (fib (- n 2)))))

(fib 20)
--- caption
naive recursion
--- result
6765
--- c
static NrgRet nr2_level(NrgCtx *c, int k, double a0, NrgCount q) {
    /* ... */
    s0 = a0;
 L0: __attribute__((unused));
    b2 = __builtin_isless(s0, 2.0);
    if (!b2) goto L4;
    return (NrgRet){s0, q};
 L4: __attribute__((unused));
    s3 = s0 - 1.0;
    /* self-call site 0 at pc 5 */
    /* ... depth check and quantum poll ... */
    { NrgRet r_ = nr2_level(c, k + 1, s3, q);
      /* ... */
      s4 = r_.r; q = r_.q; NRG_COUNT(NRG_EV_POP, 0); }
 L6: __attribute__((unused));
    s3 = s0 - 2.0;
    /* self-call site 1 at pc 7 */
    /* ... depth check and quantum poll ... */
    { NrgRet r_ = nr2_level(c, k + 1, s3, q);
      /* ... */
      s5 = r_.r; q = r_.q; NRG_COUNT(NRG_EV_POP, 1); }
 L8: __attribute__((unused));
    s3 = s4 + s5;
    return (NrgRet){s3, q};
--- c-label
C (generated)
--- note
The recursion is real C recursion: each level is a call to nr2_level, with the values kept in C doubles.
```

Compare the structure: `(< n 2)` is `__builtin_isless(s0, 2.0)`, the base case is
the early `return`, and the two recursive calls are the two calls to
`nr2_level`. The part this page elides is what makes it a Bender function and
not just C: before each call there is a depth check and a poll, so deep
recursion hands control back to the VM and fibers can still be preempted, and
the call frames are written out only when control leaves the executor.

> NOTE: This is native recursion, not a loop, because neither call is in tail
> position. A function that calls itself in tail position, such as
> `(defn fact [n acc] (if (<= n 1) acc (fact (- n 1) (* acc n))))`, is
> compiled differently: the self call becomes parameter moves plus a jump back
> to the top, so it runs as a loop at the speed of a `while`, in the VM and in
> native code, with no stack growth. There is no `recur` to write. If a closure
> captures the function's frame, the call stays a real tail call. Check the
> `native-skip` lines that `--aot --native` prints to see what was and was not
> compiled.

## How a native build fits together

<!-- AI-authored overview of the WPO pipeline and native translation units. -->

With `--aot --native`, Bender analyzes calls across the program before it
decides which functions and loops to compile to C. The compiler records
lexical information during source compilation. It can then reconstruct
static single assignment (SSA) form from bytecode to track where values
come from. The bytecode remains executable: if a native guard fails, the
VM can resume at the corresponding instruction.

Profile-guided optimization (PGO) can help choose where to spend a limited
specialization budget. For example, call counts can favor a frequently used
function that reads a temporary tuple. Eliminating that tuple still requires
proof that the program cannot observe its allocation or identity. If a
callback could retain it, Bender must preserve the object.

### Compiling generated C in parallel

By default the compiler emits a launcher and one `native.c`. For a larger
program, try splitting eligible executor bodies into separate C translation
units. Each unit can be compiled independently. For example, from a checkout
with a native build, replace `app.ben` with your entry point:

```sh
BENDER_AOT_PARTITIONS=4 BENDER_AOT_JOBS=4 BENDER_AOT_TASK_TRACE=1 \
  ./build/bender --aot app.ben --native -o app
```

`BENDER_AOT_PARTITIONS` limits the number of native C files, including
`native.c`. `BENDER_AOT_JOBS` limits concurrent compiler tasks. The launcher
is an additional task. With enough eligible executors, the example produces
the following build graph:

```text
Source and imports
        |
Bytecode and whole-program analysis
        |
        +-- app.c -------------------------> launcher.o ---+
        |                                                  |
        +-- app-native/                                    |
            native-parts.h   (shared declarations)         |
            native.c ----------------------> native.o -----+
            native-part-1.c ---------------> native-2.o ---+
            native-part-2.c ---------------> native-3.o ---+
            native-part-3.c ---------------> native-4.o ---+
                                                           |
                                   Runtime libraries --> Link --> app
```

`native.c` owns the descriptors and registers the executors in order.
`native-parts.jdn` lists the additional sources for the build. Functions
that depend on private helpers can stay in the primary file. If no bodies
can move, the compiler keeps one native unit. Look for `aot-task-start` in
the trace to see which jobs the scheduler actually launched.

### What gets reused on the next build?

Set `BENDER_WPO_INCREMENTAL=1` on both builds and use the same output path.
Bender can reuse validated inference summaries and, with Apple Clang and
Xcode's linker, native objects and the linked executable. Use a trusted
private cache directory. Cache integrity checks currently use
`/usr/bin/openssl`. Other toolchains can still build without object reuse.

An edit confined to the launcher can leave every native object reusable.
Changing the shared header can invalidate several objects at once. Look for
`wpo-cache object` and `wpo-cache link` in the build log. Even a fully cached
build spends time checking dependencies, so small programs may build faster
with the defaults.

For the exact rules in this version, see the
[partition writer](../tools/native-partition.ben),
[object planner](../tools/aot-compile-objects.ben) and
[cache validator](../tools/aot-compile-cache.ben).

### Trying SSA on a standalone function

The experimental compiler tools can capture semantic SSA during compilation
and compare it with the final bytecode. From a source checkout after `make all`:

```sh
./build/bender -e '(import ./tools/wpo/early-bytecode :as bc)
  (def choice (bc/compile-form (parse "(fn [x y] (- x y))") "leaf.ben" :ssa))
  (print (choice :mode))
  (print ((bc/instantiate choice) 11 4))'
```

`ssa` means the compiler verified the function and assembled new bytecode.
`reference` means it retained the original bytecode. Both paths return `7`.

For a small subset of numeric functions, the AI-authored `early-plan` tool
also produces portable C. Static builds and the experimental live compiler
share the same source, dependency, guard and recovery information. A failed
guard leaves the result untouched so the caller can start the original
function with its boxed arguments. The live compiler can reuse entry counts
when incremental caching is enabled. Changes to the input identity invalidate
those counts. These tools are opt-in and separate from ordinary `--native`
builds. The live loader has been tested on macOS arm64.

## Where to go next

- [Getting started](getting-started.md) shows the whole path from source to
  executable.
- [Records](records.md) describes the object layout used above.
