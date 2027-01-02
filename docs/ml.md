# Tensors and machine learning

Read the [Bender ML Book](b2l.md) or start with
[five runnable ML tutorials](ml-tutorials.md). Learn a
temperature conversion from five readings, check the gradient numerically,
then use cross-entropy and Adam to train a two-layer classifier.

## Functional regression

`(import bender.ml.regression :as reg)` provides the CPU Float64 training
functions used in [Chapter 2](b2l-02.md). `reg/synthetic` produces paired
matrices. `reg/split` returns views, while `reg/batches` materializes one
epoch and preserves the last partial batch. `reg/fit` takes a step
function, a validation score and a shuffle RNG. It returns a model and
validation history. `reg/update-model` uses half MSE and excludes the bias
from weight decay. For full MSE, double the data gradient.

`reg/least-squares` uses Householder QR on full-rank inputs. It assumes
numerical rank and can lose accuracy on ill-conditioned polynomials.
`reg/principal-directions` uses Jacobi rotations on small symmetric
matrices. Both use temporary CPU arrays internally. Check the examples
with `build/bender test/suite-regression.ben`, `make docs` and
`python3 -B test/book-site.py build/site`.

## Classification

`(import bender.ml.classification :as cls)` supplies the CPU Float64
softmax regression, confusion counts and calibration tools used in
[Chapter 3](b2l-03.md). A batch is a matrix of flattened images and a
vector of class IDs. `cls/train` shuffles each epoch with the supplied RNG.
`cls/normalize-counts` normalizes true-class columns; `cls/reliability`
reports expected calibration error with empty bins contributing zero.

The Bender programs use the first 100 examples of each label from each
official split of [Fashion-MNIST](https://github.com/zalandoresearch/fashion-mnist)
(© 2017 Zalando SE, [MIT license](https://github.com/zalandoresearch/fashion-mnist/blob/master/LICENSE)). Download
`fashion.bin` from the section and run the program in the same directory.
To reproduce the sample from the four official `.gz` files in `data/fashion`,
run `python3 tools/book-fashion.py /path/to/data/fashion`. Each record
contains the class byte followed by 784 pixels. The 1,000 training rows
precede the 1,000 validation rows. Section 3.6 splits validation rows by
class to leave enough shirts for its shifted distribution.

## Parallel training

`bender.dl.parallel` adapts a CPU objective to independent batches with
`dp/objective`. Start a worker pool with `proc/lanes-start` and stop it
after the last call. With no pool, `proc/map` executes sequentially.
Each worker receives copies, including the captured model. Keep the
objective independent of mutable global state. See the [worker API](https://github.com/metacritical/Bender/blob/master/docs/parallel-map.md)
for transport restrictions. Gradients are weighted by the number of
examples in each shard. For variable-length sequences, provide counts of
valid targets to `dp/aggregate`.

`dp/ring-sum` simulates messages and reports entries sent by each rank.
`dp/sharded-init` partitions a packed column of CPU Float64 parameters and
their Adam moments. Use `dp/sharded-step` with a reduced gradient and
`dp/gather` to rebuild the full parameter vector. These are in-process
algorithms. [Chapter 13](b2l-13.md) distinguishes calculated payloads,
worker timings and accelerator measurements.

## Gated recurrences

`bender.dl.gated` provides LSTM, GRU and minimal GRU transitions.
`gate/forward` takes token IDs in time-major order and returns scores,
keep gates and the last state. Supply that state to continue on another
window. `gate/objective` backpropagates through one window. A `nil` row
of targets suppresses direct loss there while retaining the gradient
from later time steps. `txt/chrf` and `txt/bleu` in `bender.ml.text`
implement the book's translation scores.

`bender.dl.recurrence` includes scalar affine scans, their reverse pass,
real diagonal state space filters and matrix-valued memories. `rec/memory`
and `rec/chunked-memory` return `[outputs state]`. Use a vector of write
strengths for delta-rule updates, or omit it for additive updates. Both
support zero decays and continuation from an existing state. See
[State Space Models](b2l-12.md) for examples.

## Transformers

`tr/network` in `bender.dl.transformer` returns a vector of matrices.
`tr/objective` accepts the number of heads and an optional flag for
post-normalization. Training uses learned positions. `tr/decoder` prepares
pre-normalized weights for single-sequence inference. By default it keeps
the learned positions and every KV head. Averaging adjacent key and value
heads or choosing rotary positions changes the function being evaluated.

Pass a nonempty vector of IDs to `tr/decode`. To continue, pass just
the new IDs and the previous result's `:cache`. The cache belongs to
one decoder and prefix. Appending copies previous rows and reuses their
projections. A window restricts visible keys; all rows remain in memory.
`tr/generate-tokens` accepts the sampling options from `rnn/distribution`.

`bender.dl.encoder` trains a single bidirectional attention block on
feature matrices with one row per position. Supply a label for every
row or `-1` to exclude it from the loss. `enc/patches` produces image
sequences in raster order. `bender.dl.moe` routes rows to linear experts.
The selected probabilities retain their original softmax mass. Routing
shares include requests over capacity, which are counted in `:dropped`.
See [Transformers](b2l-11.md) for runnable training and inference examples.

## Attention

`bender.dl.attention` works on individual sequences. Each input is a
CPU Float64 matrix with one row per position. `att/attend` returns the
output and the attention probabilities. A `false` mask entry excludes
a key; a fully masked query returns zeros. `att/backward` takes the saved
probabilities and output gradient and returns gradients for queries,
keys and values. For batched causal training use `dl/attention`.

`att/online` computes causal softmax attention using a running maximum
and weighted sum. `att/linear` uses a different kernel, ELU plus one,
and returns a state you can pass to the next chunk. `att/rotate` accepts
an absolute position offset so chunk boundaries preserve rotary angles.
See [Attention](b2l-10.md) for numerical comparisons and heatmaps.

## Optimizer updates

`bender.dl.optim` updates vectors of CPU Float64 matrices. Use `opt/init`
with one method or a vector of methods, then `opt/step` with gradients
and a scalar or per-matrix learning rate. Each call returns new parameters
and moments. `:adam` uses the runtime's bias correction. `:adamw` and
`:muon` apply decay directly to weights. `:muon` uses a quintic
Newton–Schulz iteration on the momentum direction. `opt/train` accepts
a function of parameters and a batch returning `[loss gradients]`.
Schedules receive the cumulative update index starting at zero. Resuming
from `:state` preserves moments and starts a fresh moving average.

`bender.dl.transformer` builds a causal decoder from the existing
embedding, RMS normalization, attention, residual and linear operations.
`tr/objective` uses tensor autodiff to return a loss and gradients.
`tr/byte-batches` samples printable ASCII; preprocess English text with
`txt/english` to collapse line breaks. [Chapter 9](b2l-09.md) shows
matched initializations, per-matrix learning rates, clipping and branching
from an immutable optimizer state.

## Sequence models

`bender.ml.text` learns byte pair merges, maps tokens to integer IDs
and counts n-grams. `txt/bpe` starts with all 256 bytes. Pass `true` as
its last argument to prevent merges across ASCII whitespace boundaries.
Use `txt/encode` and `txt/decode` to round-trip UTF-8, including words
absent from the training text. `:bos` and `:eos` insert control IDs
explicitly. The English preprocessing function discards non-ASCII letters.

`bender.dl.rnn` passes hidden state explicitly. `rnn/batches` returns
input and target vectors indexed by time, then by example. The target
is one token ahead. `rnn/train` resets state at the start of each
window and differentiates through that window. A single clipping factor
applies to all six parameter gradients. `rnn/generate-tokens` and
`rnn/beam` carry state forward one step at a time. Use a nonempty prefix
and `:temperature 0` for greedy decoding.

Run the [Chapter 8 programs](b2l-08.md) alongside `timemachine.txt`
from the book. The text fixture has D2L's SHA-1 digest
`090b5e7e70c295757f55df93cb0a180b9691891a`. The offline examples
favor small vocabularies: byte pair training rescans the corpus per
merge, and the CPU recurrent implementation forms dense one-hot rows.

## Convolution and pooling

`bender.dl.vision` uses channel-first images `[channels height width]`
and kernels `[outputs channels height width]`. `vision/patches` copies
each valid window into one matrix row. `vision/correlate` multiplies these
rows by the flattened filters. Padding is symmetric, stride moves the
window and dilation spaces out samples within a window. For a matrix,
`vision/pool` uses negative infinity at the border for `:max` and includes
zero padding in the denominator for `:mean`. Use concrete CPU Float64
tensors and keep images small: overlapping windows repeat data in memory.
See [Chapter 6](b2l-06.md) for the kernel gradient and a training example.

For [Chapter 7](b2l-07.md), `bender.dl.cnn` takes one flattened image per
row, with adjacent channels for each pixel (NHWC). The network stores
trainable parameters separately from running statistics. For example:

```bender
(import bender.dl.cnn :as cnn)
(import bender.ml.classification :as cls)
(def [train valid] (cls/fashion-small "docs/book/fashion.bin" 80))
(def m (cnn/network 7 1 [[:conv 3 3 2 1] :batch :relu :flatten [:conv 10 1 1 0]] 42))
(def [trained curve] (cnn/fit m train valid 20 (cnn/cosine 0.5 20 2)))
(pp curve)
```

Run this example from the repository root. The first convolution has
three output channels, a 3×3 kernel, stride two and one zero on each edge.
After flattening, a 1×1 convolution acts as a linear head. `cnn/gradients`
returns input and parameter gradients, scores and new running statistics.
`cnn/step` returns a new model. `cnn/forward` uses the saved statistics.
These examples use square CPU Float64 inputs and full batches.

## Multilayer perceptrons

`bender.dl.mlp` represents a network as a vector of weight and bias
structs. `mlp/forward` uses ReLU in hidden layers and produces raw scores.
`mlp/gradients` records intermediate matrices during the forward pass,
then reuses the same dropout masks in reverse. Pass probabilities for
hidden layers only. `mlp/step` returns new weights and biases. The CPU
examples use Float64. Section 4.3 checks every parameter on a small
network against a numerical derivative.

In [Chapter 4](b2l-04.md), `csv/fit-encoder` learns column means,
sample deviations and category levels from each training fold.
`csv/encode` reuses that information for the validation fold. The
house price program uses generated rows if neither CSV is present and
fails if only one exists. Run it in a new directory to protect earlier
predictions. It writes `submission.csv` without uploading anything.

## CSV columns and device choice

[Section 1.2](b2l-01.md) prepares ten houses. `bender.csv` returns a
struct with `:names`, `:columns` and `:nrows`. Each column is an immutable
vector. For example, `(filterv some? (csv/column data "NumRooms"))`
keeps observed room counts. Parsing, sorting and handling strings run on
CPU. Numeric summaries and standardization reuse tensor kernels that can
use multiple CPU cores on large inputs. Fit statistics on training rows
only when evaluating a model on held-out data.

`csv/to-tensor` accepts `:device :cpu`, `:metal` or `:mps`. GPU storage
requires `:dtype :f32`. Ordinary `:auto` tensor creation stays on CPU.
For repeated products of two compatible CPU matrices, time a representative
pair once and reuse the selected device:

```bender
(import bender.math.linalg :as la)
(def a (la/ones 128 64 :dtype :f32))
(def b (la/ones 64 32 :dtype :f32))
(def dev (la/choose-matmul-device a b :auto))
(def result (la/to (la/matmul (la/to a dev) (la/to b dev)) :cpu))
```

The selector runs one warmup and three timed products per available
backend, including transfers. It chooses the lowest successful median.
Explicit devices skip timing. Float64 stays on CPU. GPU rounding can
differ, and a choice measured with transfers may differ from the best
choice for data already on the GPU. ANE is outside this selector.

Use `bender.math.linalg` for tensors of any rank, including matrices
(rank two). Choose `bender.ml` for classical models and `bender.dl`
for neural networks. Import only what the example uses:

```bender
(import bender.math.linalg :as la)
(import bender.dl :as dl)

(def a (la/from-array [1 -2 -3 4] 2 2 :dtype :f32))
(def p (la/matmul a (la/eye 2 :dtype :f32)))
(la/to-array (dl/relu p))  # => @[1 0 0 4]
```

The libraries share the existing tensor engine. Unimported `linalg/` and `ml/` names
still work. New code should use explicit imports; `:as` chooses the call-site
prefix. Use `bender -m "$PWD/lib" script.ben` from the repository or import
directly after a normal Make or Meson install.

| Namespace | Where new APIs belong |
|---|---|
| `bender.math.linalg` | Tensors, algebra, graph evaluation and differentiation, and device selection for those operations. |
| `bender.math.*` | Space for other math libraries. This change does not add an umbrella module. |
| `bender.ml` | Preprocessing, regression and metrics. Earlier neural operations remain available for compatibility. |
| `bender.plot` | Standalone SVG line charts, scatter plots, histograms and heatmaps. |
| `bender.dl` | Neural layers, losses, parameter-tree gradients, optimizers and training. |
| `bender.dl.tardigrad` | Inspect scalar graphs or take a tensor descent step using the existing differentiation engine. |

The [classification](b2l-03.md) and [convolution](b2l-06.md) labs use
`dl/softmax`, `dl/corr2d` and `dl/max-pool2d` on concrete nonempty CPU
matrices. These forward operations produce new `:f64` tensors. Pass logits
directly to `dl/cross-entropy` for a differentiable training loss. The
single-channel window operators use a positive stride, no padding and
discard incomplete windows.

## Plotting data

Use a current source build. Each plot returns SVG text. Write it with `spit`
and open the result in a browser. No GUI or plotting package is required.

```bender
(import bender.plot :as plot)
(import bender.ml :as ml)
(def reviews ["good" "easy to follow" "worth seeing" "good story"])
(def lengths (map (comp length ml/tokenize) reviews))
(def edges [0 1 2 3 4])
(pp (plot/bin-counts lengths edges))
(spit "reviews.svg" (plot/histogram lengths edges :xlabel "tokens per review"))
(spit "points.svg" (plot/scatter [1 2 3] [1 2 1] :xlabel "tokens" :ylabel "reviews"))
```

`ml/tokenize` splits on Unicode whitespace and preserves punctuation.
The four bin counts are `[0 1 2 1]`. Only the last interval includes its
right endpoint. Samples outside the supplied edges are excluded. Use
`plot/line` for one or more curves with a common x axis, or `plot/heatmap`
for rectangular rows. Pass finite numbers; convert tensors to sequences
with `la/to-array` first.

See [review lengths](b2l-19.md#19-1-sentiment-analysis-and-the-dataset)
and [MovieLens ratings](b2l-30.md#30-2-the-movielens-dataset) for complete
dataset examples. Run each downloaded script from the directory containing
the extracted dataset. The script writes its named SVG in that directory.

## Where the work runs

- **CPU:** The default, including `:auto`. Use `(la/devices)` to inspect
  capabilities. The CPU path supports `:f64` and `:f32`.
- **Metal and MPS:** Explicit Float32 device paths on supported macOS builds.
  For example, `(la/to a :mps)` transfers `a` to MPS; use `la/to` on both
  operands before a device matrix product. Unsupported requests fail, rather
  than silently using CPU or changing dtype. See the [Metal](internals/metal-f32-backend.md)
  and [MPS](internals/mps-f32-backend.md) contracts.
- **ANE:** `la/ane-info` and `la/ane-matmul` expose an opt-in
  [private prototype](internals/linalg-ane-prototype.md), not a generally
  supported tensor device. `dl/compile-step` also has an experimental
  `:ane-hybrid` policy; state and non-projection work stay on CPU. A successful
  private call is not proof of physical ANE execution.
- **CUDA:** Capability metadata only; there is no CUDA execution backend yet.

UI rendering is separate from compute. `bender.ui` is an empty namespace
reserved for future widget work.
