# Ways of the Bender

You have a thermometer that writes a Celsius reading every hour. Yesterday
it recorded `18`, `21`, `0` and `25`. How do you report the average and
count the hours at or above 20 °C? Tomorrow the thermometer may send a
blank line or the word `offline`. Your report should keep zero, ignore
blanks and explain a bad reading.

Build the report in a new directory. Start with the [installation
guide](building.md) and check `bender -v`. The first six examples are
independent: paste each into `bender` or save it under the filename in
its first comment and run `bender filename.ben`. Starting with lesson 7,
save the files together. The shell commands use a POSIX shell.

## 1. Read a call from the inside out

```bender
# file: average.ben
(def total (+ 18 21 0 25))
(def hours 4)
(print (/ total hours))          # 16
(print (if (>= 21 20) "warm" "cool"))  # warm
```

The first position in a call tells Bender what to run. `(+ 18 21 0 25)`
computes 64, `def` gives that value a name, and `/` divides it by four.
`if` evaluates the test and then one branch. Only `false` and `nil` are
false in a condition. `(if 0 "present" "missing")` returns `"present"`.

Try `(doc reduce)` in the [REPL](getting-started.md#the-repl). It shows
how to replace the fixed list of arguments with a collection. Use the up
arrow to recall a line. `bender -n` turns off color.

## 2. Give the data a shape

```bender
# file: data.ben
(def day {:station "roof" :values [18 21 0 25]})
(def {:station name :values xs} day)
(def [first-hour second-hour] xs)
(assert (= 18 first-hour))
(assert (= 21 second-hour))
(assert (= 0 (xs 2)))
(assert (nil? (get day :battery)))
(print name ": " (length xs))    # roof: 4
```

`{}` makes a struct and `[]` a tuple. Both are immutable. `:station` is
a keyword. The pattern following `def` binds `name` and `xs` by key.
Tuple patterns bind by position; indices start at zero. Write `(day :values)`
or `(get day :values)` for lookup. `(:values day)` asks for a method.

**Exercise:** add a station called `"garden"` without changing `day`.
`(assoc day :station "garden")` returns the new struct. `(day :station)`
still gives `"roof"`.

## 3. Make the threshold a parameter

```bender
# file: threshold.ben
(defn at-least [limit]
  (fn [reading] (>= reading limit)))
(def warm? (at-least 20))
(def xs [18 21 0 25])
(assert (warm? 20))
(assert (not (warm? 19)))
(print (length (filter warm? xs)))        # 2
(print (/ (reduce + 0 xs) (length xs)))  # 16
```

`at-least` returns a function. It remembers `limit` after the call has
returned. This is a closure. `filter` keeps readings that pass the test.
`reduce` starts with zero and adds each reading, so it returns zero for
an empty collection. An empty collection has no average. Decide what to
do about it before dividing.

## 4. Follow a pipeline

```bender
# file: pipeline.ben
(def excess
  (->> [18 21 0 25]
       (filter |(>= $ 20))
       (map |(- $ 20))
       (reduce + 0)))
(print excess)  # 6
```

`|(- $ 20)` abbreviates `(fn [x] (- x 20))`. The `->>` macro inserts
the preceding value as the last argument of the next call. After the
filter the values are `21` and `25`. Subtracting 20 gives `1` and `5`.
This sum measures how far the warm readings exceeded the threshold.

Use `->` when the collection belongs first, as in
`(-> {:count 3} (assoc :count 4) (get :count))`. These are syntax
transformations. They introduce no worker threads. See [threading
forms](bender-thread.md).

## 5. Own the mutable parts

```bender
# file: snapshots.ben
(def pending @[])
(each x [18 21 0] (array/push pending x))
(def saved (tuple/slice pending))
(array/push pending 25)
(assert (= 3 (length saved)))
(assert (= 4 (length pending)))
(def counts @{:warm 0 :cool 0})
(each x pending
  (def key (if (>= x 20) :warm :cool))
  (put counts key (inc (counts key))))
(print (counts :cool))  # 2
```

`@[]` is a mutable array. `@{}` is a mutable table. A `def` fixes the
binding, while `array/push` changes the array it names. `tuple/slice`
copies the outer sequence; any mutable elements would still be shared.
Keep `pending` private and give the next part of the program a snapshot.

## 6. Count without an intermediate collection

```bender
# file: count.ben
(defn count-warm [xs limit]
  (defn walk [i hits]
    (if (= i (length xs))
      hits
      (walk (inc i) (if (>= (xs i) limit) (inc hits) hits))))
  (walk 0 0))
(assert (= 0 (count-warm [] 20)))
(assert (= 2 (count-warm [20 21 19] 20)))
(print (count-warm [18 21 0 25] 20))  # 2
```

At entry to `walk`, `hits` counts qualifying readings before index `i`.
The recursive call is the last action in its branch. Bender can reuse
the frame. Adding one **after** the call would leave work for each caller.
A `var` and `each` loop express the same calculation in the next lesson.

## 7. Build a module

Save this complete file as `readings.ben`. The report accepts readings
from −100 to 100 °C inclusive. This is a limit chosen for this sensor.
`scan-number` accepts Bender numeric syntax. The range check also rejects
infinities and NaN. You can test the module without opening a file.

```bender
# file: readings.ben
(defn- reading [text line]
  (def value (scan-number text))
  (unless (and (number? value) (<= -100 value 100))
    (error (string "bad reading at line " line ": " text)))
  value)

(defn parse-day
  "Read one Celsius value per nonblank line. Return a tuple."
  [text]
  (def values @[])
  (eachp [i raw] (string/split "\n" text)
    (def field (string/trim raw))
    (unless (= field "")
      (array/push values (reading field (inc i)))))
  (tuple/slice values))

(defn summarize
  "Count readings at or above limit and compute the mean."
  [xs limit]
  (def n (length xs))
  (when (= n 0) (error "no readings"))
  (var total 0)
  (var warm 0)
  (each x xs
    (set total (+ total x))
    (when (>= x limit) (set warm (inc warm))))
  {:count n :mean (/ total n) :warm warm})
```

`defn-` keeps the single-field parser private. `eachp` supplies both
index and value, so even ignored lines count toward error locations.
`var` creates a local binding that `set` can change. Keeping that state
inside `summarize` makes repeated calls independent.

## 8. Test the boundaries

```bender
# file: check.ben
(import ./readings :as r)
(def xs (r/parse-day " 18\r\n21\n\n0\n25\n"))
(assert (deep= xs [18 21 0 25]))
(assert (deep= (r/summarize xs 20) {:count 4 :mean 16 :warm 2}))
(assert (= 1 ((r/summarize [20] 20) :warm)))
(assert (deep= (r/parse-day "-100\n100") [-100 100]))
(assert (= "bad reading at line 3: offline"
           (try (r/parse-day "10\n\noffline") ([e] e))))
(assert (= "no readings"
           (try (r/summarize (r/parse-day " \n") 20) ([e] e))))
(print "checks passed")
```

Run `bender check.ben`. `try` returns the normal value on success. Its
handler `([e] e)` returns the error value so an assertion can compare it.
Change the warm comparison to `>` and the single-reading check will fail.
Restore `>=` before continuing.

`./readings` resolves relative to the importing source. Registered
libraries use dotted names such as `bender.clj.spec`. Both forms let you
choose a local alias. See [module namespaces](module-namespaces.md).

## 9. Write the command-line program

```bender
# file: report.ben
(import ./readings :as r)
(try
  (do
    (def path (or (get (dyn :args) 1) (error "usage: report FILE")))
    (def result (r/summarize (r/parse-day (string (slurp path))) 20))
    (print "count=" (result :count) " mean=" (result :mean)
           " warm=" (result :warm)))
  ([e] (eprint e) (os/exit 1)))
```

```sh
printf '18\n21\n0\n25\n' > day.txt
bender report.ben day.txt
```

Expect `count=4 mean=16 warm=2`. Argument zero identifies the program.
Argument one names the input. `slurp` reads the entire file, so use
small files here. `eprint` sends failures to standard error; `os/exit 1`
lets another program detect the failure.

```sh
printf '18\noffline\n' > broken.txt
bender report.ben broken.txt
```

This should exit with status 1 and print `bad reading at line 2: offline`.
Running with no filename prints the usage message. Both failures leave
standard output empty.

## 10. Check a property with Spec

For any two readings, shifting both readings and the threshold by five
should preserve the warm count. Test every integer pair from −3 to 3.
If using a source checkout, set `BENDER_PATH` to its absolute `lib`
directory before running this file.

```bender
# file: property.ben
(import ./readings :as r)
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(defn hits [x y] ((r/summarize [x y] 0) :warm))
(def inputs (s/tuple (t/integers -3 3) (t/integers -3 3)))
(def report
  (t/check hits inputs :ret int?
    :property (fn [[x y] result]
                (= result ((r/summarize [(+ x 5) (+ y 5)] 5) :warm)))))
(assert (report :pass?))
(print (report :tested))
```

Run `bender property.ben`. There are 49 pairs. The property would also
pass if the counter always returned zero. Keep the examples from lesson
8 to catch that bug. [Executable specifications](clj-spec.md) explains
how to replay a failure and choose a sampling budget for larger domains.

## 11. Pause and resume a producer

```bender
# file: producer.ben
(def source (fiber/new (fn []
                         (each x [18 21 0 25] (yield x))
                         :done)))
(def received @[])
(while true
  (def next-value (resume source))
  (when (= next-value :done) (break))
  (array/push received next-value))
(assert (deep= received @[18 21 0 25]))
(print (length received))  # 4
```

`yield` hands one value back. The next `resume` continues the same loop.
The last return is `:done`, a value the numeric sensor cannot produce.
Stop before resuming a finished fiber. For tasks scheduled by the event
loop, let a channel carry the answer:

```bender
# file: channel.ben
(import ./readings :as r)
(def inbox (ev/chan 1))
(ev/go (fn [] (ev/give inbox (r/summarize [18 21 0 25] 20))))
(print ((ev/take inbox) :mean))  # 16
```

The receiver waits until a task sends a value. In a service, send a
success or error on every path and set a deadline. Here the producer
uses a known nonempty tuple. The [trampoline wave](benchmarks.md#million-hop-trampoline-wave)
measures a much longer chain of dependent operations.

## 12. Build, compare and extend

Install a [C toolchain](building.md). From the same directory, build a
standalone executable and compare its output against source execution:

```sh
bender --no-jit report.ben day.txt > expected.txt
bender build report.ben --production --backend c --no-jit -o report
./report day.txt > actual.txt
cmp expected.txt actual.txt
```

`cmp` prints nothing when both files match. Also run `./report broken.txt`
and check the status and error. See the [compiler guide](compiler.md)
for build profiles and the [architecture guide](architecture.md) for
how compiled code shares the runtime with the VM.

**Practice:** accept a threshold as the second argument. Parse it once
before reading the file, default to `20` when omitted and reject
unparseable text. For `day.txt`, a limit of `21` gives two warm hours,
`22` gives one and `0` gives four. Add all three checks before changing
the report. Leave `summarize` alone: it already takes the limit.

**Source checkout:** `make test-ways` runs the code blocks with Python
3 and a local C toolchain in a temporary directory. It checks output and
error behavior in source and production builds.

**Next project:** the thermometer now reports raw sensor values. Learn
their conversion to Celsius in [five machine learning tutorials](ml-tutorials.md),
then train a network to flag readings outside a comfortable range.

<!-- Tutorial and verification AI-authored by OpenAI GPT-6.3 Astra. -->
