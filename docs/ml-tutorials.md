# Machine learning with Bender: five tutorials

For the textbook and paired Python and Bender examples, open the
[Bender ML Book](b2l.md).

Your thermometer reports a raw number. A reference thermometer reports
degrees Celsius. Can you learn the conversion from five pairs of readings?
Once you can, try two different questions: is the temperature rising, and
has it moved too far in either direction?

These short experiments follow the learn-by-running approach of
[Dive into Deep Learning](https://d2l.ai/). The examples use synthetic
readings, so you can check the answers yourself. Each file runs on its
own using Bender's bundled CPU libraries. You need no GPU, package
manager, network connection or external dataset to run them.

| Lesson | What you will do | Complete program |
|---|---|---|
| [Tensors](#tensors) | Convert three readings with one matrix product | [tensors.ben](../examples/ml/tensors.ben) |
| [Gradients](#gradients) | Check an automatic derivative with two measurements | [gradient.ben](../examples/ml/gradient.ben) |
| [Linear regression](#linear-regression) | Fit a slope and an offset, then predict a new reading | [regression.ben](../examples/ml/regression.ben) |
| [Classification](#classification) | Learn to distinguish a rise from a fall | [trends.ben](../examples/ml/trends.ben) |
| [A two-layer network](#a-two-layer-network) | Train a two-sided temperature alarm with Adam | [alarms.ben](../examples/ml/alarms.ben) |

## Run the examples

With a current [Bender installation](building.md), save a program from
the table and run `bender tensors.ben`, substituting its filename. From
a [source checkout](https://github.com/metacritical/Bender#build-and-run),
run these commands in the repository root:

```sh
make -j4 NATIVE_EXECUTORS=1 all
export BENDER_PATH="$PWD/lib"
build/bender examples/ml/tensors.ben
build/bender examples/ml/gradient.ben
build/bender examples/ml/regression.ben
build/bender examples/ml/trends.ben
build/bender examples/ml/alarms.ben
```

New to Lisp? [Ways of the Bender](ways-of-the-bender.md) introduces
calls, bindings, loops and modules. Here `la` names the tensor library
and `ml` names the model and training library. The examples use the
default CPU `:f64` tensors throughout.

## Tensors

Start with a known conversion: multiply the reading by two and add three.
For a reading of `-2`, you should get `-1` °C. To apply the same rule to
many readings, make a table with one row per reading and a second column
of ones. Each row `[x 1]` multiplied by the column of weights gives
`x * 2 + 1 * 3`. The constant feature lets us learn an offset later.

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def rows (la/from-array [-2 1  0 1  2 1] 3 2))
(def weights (la/from-array [2 3] 2 1))
(def degrees (ml/linear rows weights))
(assert (deep= [3 1] (la/shape degrees)))
(assert (deep= (la/to-array degrees) (la/to-array (la/matmul rows weights))))
(pp (la/to-array degrees))
```

Run [tensors.ben](../examples/ml/tensors.ben). It prints `@[-1 3 7]`.
`la/from-array` fills the rows in order. The shapes `[3 2]` and `[2 1]`
share an inner dimension of two, so the result has shape `[3 1]`.
`la/to-array` flattens it for display. `ml/linear` projects the final
axis of the input. For these two matrices, `la/matmul` gives the same
answer. `la/mul` multiplies elements individually.

**Try it:** change the weights to `[2 0]`. Which column stops affecting
the prediction? You should get `@[-4 0 4]`.

## Gradients

Imagine you have lost the calibration settings. The reference instrument
gave you these five pairs:

| Raw reading | −2 | −1 | 0 | 1 | 2 |
|---|---:|---:|---:|---:|---:|
| Reference °C | −1 | 1 | 3 | 5 | 7 |

How wrong is a guess of zero for both weights? Square each prediction
error and take the mean: `(1 + 1 + 9 + 25 + 49) / 5 = 17`. This is
the **loss**. A gradient gives the local rate of change of that loss
with respect to each weight.

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def x (la/from-array [-2 1  -1 1  0 1  1 1  2 1] 5 2))
(def y (la/from-array [-1 1 3 5 7] 5 1))
(defn loss [w]
  (def error-vector (la/sub (ml/linear x w) y))
  (la/mean (la/mul error-vector error-vector)))

(def w (la/zeros 2 1))
(def [value grad] (ml/value-and-grad w loss))
(def h 0.0001)
(def delta (la/from-array [h 0] 2 1))
(def estimate (/ (- (loss (la/add w delta)) (loss (la/sub w delta))) (* 2 h)))
(assert (< (math/abs (- estimate (la/at grad 0 0))) 1e-7))
(printf "loss=%.2f slope=%.2f offset=%.2f" value (la/at grad 0 0) (la/at grad 1 0))
```

[gradient.ben](../examples/ml/gradient.ben) prints
`loss=17.00 slope=-8.00 offset=-6.00`. The last two numbers are
derivatives. Both are negative, so a small increase in either weight
will reduce the loss at this starting point.

The check nudges just the slope up and down by `h`. Dividing the change
in loss by the distance `2 * h` estimates the derivative independently.
`la/at` uses zero-based indices. We allow a small rounding error.

**Try it:** replace `[h 0]` with `[0 h]` and compare `estimate` to
`(la/at grad 1 0)` in the assertion. You should now recover `-6`.

## Linear regression

Use the gradient to change the weights. **Gradient descent** subtracts
the gradient multiplied by a learning rate. At a rate of `0.25`, the
first step takes the weights from `[0 0]` to `[2 1.5]`. Check the loss
before the second update: every prediction is now 1.5 degrees too low,
so the mean squared error should be `2.25`.

Keep the imports, `x`, `y` and `loss` from the previous lesson. Replace
everything from `(def w ...)` onward with this code, or run the complete
[regression.ben](../examples/ml/regression.ben).

```bender
(var w (la/zeros 2 1))
(for step 0 24
  (def [value grad] (ml/value-and-grad w loss))
  (when (< step 2) (printf "step=%d loss=%.2f" step value))
  (set w (la/sub w (la/mul 0.25 grad))))

(def probe (la/from-array [3 1] 1 2))
(def prediction (la/at (ml/linear probe w) 0 0))
(assert (< (loss w) 1e-12))
(assert (< (math/abs (- prediction 9)) 1e-6))
(printf "slope=%.3f offset=%.3f prediction=%.3f" (la/at w 0 0) (la/at w 1 0) prediction)
```

```text
step=0 loss=17.00
step=1 loss=2.25
slope=2.000 offset=3.000 prediction=9.000
```

Each of the 24 updates uses all five rows. The last two assertions check
different things: accuracy on the training rows and a prediction for `3`,
which lies outside the training range. Because we made the data ourselves,
we know `9` is correct. With a real instrument, reserve independent
reference readings to evaluate the calibration.

**Try it:** run only one step. The first assertion after training should
fail. Print `prediction` before that assertion to see why: it is `7.5`.

## Classification

Now take two readings, earlier and later. Predict class `0` for a fall
and `1` for a rise. The pair `[-2 -1]` is a rise even though both
readings are negative. A classifier that only checks the sign of the
last reading would get it wrong.

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def pairs (la/from-array [-1 1  1 -1  -2 -1  -1 -2] [1 4 2]))
(def labels [[1 0 1 0]])
(defn loss [w]
  (ml/cross-entropy (ml/linear pairs w) labels :valid [[true true true true]]))

(var w (la/zeros 2 2))
(printf "initial loss=%.3f" (loss w))
(for step 0 40
  (def [_ grad] (ml/value-and-grad w loss))
  (set w (la/sub w (la/mul 0.25 grad))))

(def scores (ml/linear (la/from-array [1 2  2 1] [1 2 2]) w))
(defn trend [i]
  (if (> (la/at scores 0 i 1) (la/at scores 0 i 0)) "rising" "falling"))
(assert (< (loss w) 0.1))
(print (trend 0) ", " (trend 1))
```

[trends.ben](../examples/ml/trends.ben) prints `initial loss=0.693`
and then `rising, falling` for two new pairs. Here is how to read the
training call:

- `ml/linear` produces two raw scores, or **logits**, per pair. Its
  output has shape `[batch positions classes]`, here `[1 4 2]`.
- `ml/cross-entropy` takes those scores directly. It computes the mean
  negative log probability of the correct classes. Initially the scores
  tie, so each class has probability `1/2` and the loss is `log(2)`.
- `labels` and the `:valid` mask have one entry per position. A `false`
  skips a position, for example a padding row. At least one must be valid.
- At prediction time the larger score also has the larger softmax
  probability. Comparing scores is enough to choose the class.

**Try it:** replace the two test pairs with `[2 1  1 2]`. The answers
should reverse. What should happen for `[1 1]`? The training set has no
equal pairs. This application would need a rule or a third class for ties.

## A two-layer network

Suppose you want an alarm for temperatures far **below or above** a
target. Use a signed deviation from that target. A single linear score
difference can cross zero only once. We need a decision that changes
twice as the deviation goes from cold to comfortable to hot.

In [alarms.ben](../examples/ml/alarms.ben), a hidden layer first
computes three features. The initial weights turn `[x 1]` into
`[x -x 1]`. **ReLU** replaces each negative element with zero. At `-3`
the result is `[0 3 1]`; at `3` it is `[3 0 1]`. Now the output layer
can use either extreme as evidence for an alarm.

```bender
(import bender.math.linalg :as la)
(import bender.dl :as dl)

(def train (la/from-array [-3 1  -2 1  -0.5 1  0.5 1  2 1  3 1] [1 6 2]))
(defn model [x p]
  (def hidden (dl/relu (dl/linear x (p :input))))
  (dl/linear hidden (p :output)))
(defn loss [p]
  (dl/cross-entropy (model train p) [[1 1 0 0 1 1]]
                    :valid [[true true true true true true]]))

(def initial {:input (la/from-array [1 -1 0  0 0 1] 2 3)
              :output (la/zeros 3 2)})
(def options {:lr 0.05 :beta1 0.9 :beta2 0.999 :eps 1e-8})
(var state (dl/adam-init initial))
(for step 0 80
  (def [_ grads] (dl/value-and-grad (state :params) loss))
  (set state (dl/adam-step state grads options)))

(def trained (state :params))
(def scores (model (la/from-array [-2.5 1  0 1  2.5 1] [1 3 2]) trained))
(assert (< (loss trained) 0.05))
(for i 0 3
  (print (if (> (la/at scores 0 i 1) (la/at scores 0 i 0)) "alarm" "safe")))
```

You should see `alarm`, `safe`, `alarm` on separate lines. Both matrices
are trainable. `dl/value-and-grad` returns a structure with the same
`:input` and `:output` keys as the parameters. **Adam** keeps running
averages of gradients and squared gradients to scale each update.
`dl/adam-step` returns a new state. Keep that state between steps so the
optimizer retains its history.

**Try it:** initialize `:input` with `(la/zeros 2 3)` as well. The loss
check should fail. Every hidden value starts at zero, Bender uses a zero
ReLU derivative there, and neither matrix gets a useful gradient. Restore
the original initialization before continuing.

## Debug or extend a model

- **Shape errors:** check `(la/shape x)` before each projection. Its last
  dimension must equal the first dimension of the weights. During
  differentiation, use matching shapes for elementwise tensor operations.
  The extra column of ones in the calibration avoids broadcasting a bias.
- **Gradient errors:** keep trainable tensors on the CPU in `:f64`.
  Return one scalar loss. Use `la/at` and `la/to-array` to inspect concrete
  results outside the differentiated function.
- **A more realistic test:** add noise to the training readings. Keep
  the test readings separate and report their mean absolute error. The
  near-zero loss check assumes a perfect line and will need to change.

For device options and API names see [Tensors and machine learning](ml.md).
From a checkout with Python 3 and a C toolchain, `make test-ways` checks
the tutorial files and runs the examples. The synthetic alarm illustrates
classification; real safety decisions require validated sensors and limits.

<!-- Original tutorials, programs and verification AI-authored by OpenAI GPT-6.3 Astra. -->
