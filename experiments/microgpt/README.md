# Multicore MicroGPT in Bender

This AI-authored experiment is based on Andrej Karpathy's MicroGPT. It uses scalar autodiff, not a tensor library. Each optimizer step sends the same weights and disjoint minibatch slices to persistent CPU threads. The coordinator reduces gradients in fixed shard order, updates a single model with Adam, and saves one Bender checkpoint.

## Run

From the repository root, with `build/bender` available and a corpus of one ASCII document per line:

```sh
./build/bender experiments/microgpt/microgpt-parallel.ben train train.txt names.model large 60 24 8 val.txt
./build/bender experiments/microgpt/microgpt-parallel.ben eval names.model val.txt
./build/bender experiments/microgpt/microgpt-parallel.ben sample names.model 10
```

`microgpt.ben input.txt [steps]` is the original scalar demo: one shuffled document per optimizer update, followed by sampling. `microgpt-parallel.ben` exposes the multicore trainer via its `train` subcommand. It also accepts the older inference benchmark syntax `CORPUS [STEPS] [SAMPLES] [WORKERS] [REPEATS]`.

For `train`, the positional arguments after the output path are preset, update count, documents per update, worker count, and optional validation corpus. The trainer streams the training file in input order and wraps at EOF; shuffle and split the corpus before running. Validation should not contain training examples and must use the training alphabet. The loss is the mean of per-document mean token negative log-likelihoods. The presets use four attention heads, an MLP expansion of 4, and untied token embeddings and output weights.

| Preset | Layers | Width | Context | Parameters (27 tokens) |
| --- | ---: | ---: | ---: | ---: |
| `tiny` | 1 | 16 | 16 | 4,192 |
| `wide` | 2 | 32 | 32 | 27,328 |
| `large` | 2 | 64 | 64 | 105,856 |

The model file stores architecture, byte vocabulary, and weights. It is for inference/evaluation, not resumable training. Only load trusted model files, as Bender's `unmarshal` is used. The example does not implement PyTorch interoperability or optimized CPU/GPU tensor kernels.

## Reproduce the names split

Use Python only for this optional data-preparation step; training itself is in Bender.

```sh
curl -fsSL https://raw.githubusercontent.com/karpathy/makemore/988aa59/names.txt -o names.txt
python3 experiments/microgpt/split-names.py names.txt names-split
./build/bender experiments/microgpt/train.ben train names-split/train.txt names.model wide 60 16 8 names-split/val.txt
```

The split deduplicates names, holds out 256 stratified by length, and shuffles the remaining 29,238 deterministically. This run uses only the first 960 training names (60 batches of 16), not the entire training split.

On an Apple M2 Pro, the `wide` run with eight workers took 56.28 seconds in the training loop, excluding evaluation and saving. Held-out loss went from 3.432395 before training to 2.385850 after training. This checks learning against the model's own initialization, not against a trained `tiny` baseline.

The `large` run used the same split and eight workers, but 60 batches of 24 (1,440 training names). Its training loop took 23.56 seconds after the model switched to one reverse-mode entry per dot product instead of an entry per scalar multiply and add. Held-out loss went from 3.719501 to 2.349522, also reproduced after reloading `names-large.model`. The larger run used more training examples and the tape implementation changed; these runs are not a controlled speed or model-quality comparison.

```sh
./build/bender experiments/microgpt/microgpt-parallel.ben train names-split/train.txt names-large-new.model large 60 24 8 names-split/val.txt
./build/bender experiments/microgpt/check-gradients.ben
```

## TinyStories

Train a 32,768-parameter byte-level GPT (two layers, width 32, four heads, 64-byte context) from scratch, then prompt it:

```sh
python3 experiments/microgpt/prepare-stories.py tinystories-data
./build/bender experiments/microgpt/stories.ben train \
  tinystories-data/train.txt tinystories-data/validation.txt stories.model 450 16 8
./build/bender experiments/microgpt/stories.ben eval stories.model tinystories-data/validation.txt
./build/bender experiments/microgpt/stories.ben sample stories.model 'Once upon a time, ' 220 42 0.6
./build/bender experiments/microgpt/check-stories.ben
```

The Python preparation script downloads the first 1,024 train and 128 validation rows from the official [TinyStories dataset](https://huggingface.co/datasets/roneneldan/TinyStories). It folds common Unicode punctuation to ASCII, removes remaining non-ASCII characters after NFKD normalization, and collapses whitespace. The trainer shuffles windows from throughout each story instead of truncating every story to its opening. Validation scores one seeded window per held-out story, weighting by the number of byte/EOS targets. Inference resets learned positions and rebuilds a suffix of the KV cache when the context is full. The `sample` arguments after the model path are prompt, maximum new bytes, seed, and temperature.

[Karpathy's TinyLlamas](https://huggingface.co/karpathy/tinyllamas) are Llama 2 models, not this architecture. The closest reference, `stories260K`, uses a 512-token subword vocabulary, a 512-token context, five layers, and GPU training. The Bender run uses neither its weights nor its tokenizer; byte-level perplexity is not directly comparable to subword perplexity.

The saved `tinystories-32k.model` ran 450 updates, consuming 7,200 shuffled windows and 446,409 byte/EOS targets in 858.88 seconds of training on eight CPU workers. Held-out NLL on 128 story windows fell from 4.673413 to 1.772170 (perplexity 107.063 to 5.884); the reloaded checkpoint reproduced the held-out score. The sample `Once upon a time, there was a day, "Da id the was say, Ben wher sail dand ...` illustrates the limit: it learned familiar openings and word fragments, not coherent stories.

### GPT-4 Clean comparison

Train a second model on [Karpathy's cleaned GPT-4 subset](https://huggingface.co/datasets/karpathy/tinystories-gpt4-clean) without changing the model or optimizer. The preparation script follows the dataset card's row ranges: 1,024 rows starting at 20,000 for training and 128 rows starting at 10,000 for validation. Test rows are unused.

```sh
python3 experiments/microgpt/prepare-stories.py tinystories-clean-data --corpus gpt4-clean
./build/bender experiments/microgpt/stories.ben train \
  tinystories-clean-data/train.txt tinystories-clean-data/validation.txt stories-clean.model 450 16 8
./build/bender experiments/microgpt/stories.ben sample stories-clean.model 'Once upon a time, ' 220 42 0.6
./build/bender experiments/microgpt/compare-stories.ben \
  experiments/microgpt/tinystories-32k.model stories-clean.model \
  tinystories-data/train.txt tinystories-clean-data/train.txt tinystories-clean-data/validation.txt
```

The comparison draws one identical window per story for both models, excluding exact aligned training-window matches against either corpus. This does not detect paraphrases or overlaps at other offsets. No full validation story exactly matched either training subset after normalization.

The GPT-4 Clean run consumed 444,754 byte/EOS targets in 1,068.58 seconds on eight CPU workers. Its own validation loss fell from 4.666557 to 1.736884; reloading `tinystories-gpt4-clean-32k.model` reproduced that score. Paired results (lower is better):

| Held-out corpus | Paired windows | Original-trained NLL | Clean-trained NLL |
| --- | ---: | ---: | ---: |
| GPT-4 Clean | 125 | 1.784331 | 1.752572 |
| Original | 123 | 1.805791 | 1.807468 |

This is one run per corpus. The training samples are from different sources within the parent dataset, so the comparison does not isolate the effect of the cleaning rules. The GPT-4 Clean model learns plausible story openings but still generates malformed words and sentences.

### Optional Metal inference for TinyStories

The AI-authored GPU sampler supports `mps` (Apple Metal Performance Shaders)
and `metal` (Bender's custom Metal kernel). CPU is still the default:

```sh
./build/bender experiments/microgpt/stories.ben sample stories.model 'Once upon a time, ' 24 42 0.65 mps
./build/bender experiments/microgpt/check-mps.ben
```

The GPU path uses the existing checkpoint format. It uploads Float32
projection weights once and batches prompt projections across the active
context. During decoding each projection is a single-row product. Attention,
RMS normalization, activations, residuals, sampling, and the KV cache stay
on the CPU; activations are uploaded and results read back per projection.
The explicit GPU choice errors if unavailable, with no CPU substitution for
its projections. Training and evaluation are unchanged, and there is no ANE
path. Rounding may change samples near categorical decision boundaries.

The parity test compares prompt and incremental logits against the scalar
model and checks completed dispatch counts. On the TinyStories 32K checkpoint,
a single 24-byte sampling smoke on M2 Pro emitted identical text in CPU, MPS,
and custom Metal modes (whole-process times about 0.08, 0.10, and 0.10 s).
This is not a performance benchmark; no speedup is claimed. For this small
model, per-projection transfers and synchronization can dominate.

### Clojuresque trainer: first CPU compatibility milestone

`mps_clojuresque.ben` is the unchanged AI-authored target design, not a CLI
trainer. The scoped CPU compatibility experiment reuses its actual
initialization forms and implements data-first `linear` and `reduce-through`.
The check verifies seeded Float32 initialization and compares two CPU Float64
batched projection updates against the scalar tape and Adam implementation,
including loss, gradients, weights, and both optimizer moments:

```sh
./build/bender experiments/microgpt/check-clojuresque-cpu.ben
```

The projection uses squared error to stay within the existing graph AD
contract. It is not transformer training, and nothing runs on MPS here.
The next milestone is a complete CPU transformer step: embeddings and
position adds, causal attention and softmax, normalization and activation,
masked cross-entropy, and differentiation over nested parameters. Prove
loss, gradients, and updates against the existing scalar GPT before
benchmarking throughput or enabling an accelerator policy.

### ML API and the exact-source prelude

The AI-authored training runtime uses `ml/` for model primitives and
parameter-tree differentiation, `ml/data/` for corpus batching, and `ml/io/`
for reporting and checkpointing. General tensor operations remain `linalg/`.
Use names such as `ml/linear` and `ml/rmsnorm` in ordinary programs. To load
short aliases for the unchanged design specimen, use:

```sh
./build/bender --keyword-lookup -l ./experiments/microgpt/training-prelude \
  -t ./experiments/microgpt/mps_clojuresque corpus.txt checkpoint.bin
```

This runs the unchanged specimen's 450-update trainer on macOS 13 or later
with an available MPS device. The first batch fixes the input signature.
`ml/compile-step` traces model and Adam operations into one Level0 MPSGraph
executable, with explicit reverse rules for masked attention and loss.
After the initial CPU Float32 weights and moments are bound, model state
stays on the GPU; each step binds a fresh batch and Adam correction scalars.
Bender does not schedule a CPU fallback. `report!` downloads only a scalar;
checkpointing explicitly downloads the final state and never overwrites an
existing destination. The CPU Float64 policy remains separate. The MPS
arithmetic is Float32 and assumes finite, representable model intermediates;
it does not promise the CPU path's nonfinite-input diagnostics or bitwise
results. Apple's scheduler is not independently instrumented; this uses
Level0, an explicit Metal device and no Bender CPU or ANE fallback.

`test/suite-training-mps-full.ben` checks two resident updates from the exact
specimen against a CPU Float64 oracle with changing masked batches. The
opt-in prelude does not rewrite source. Tool mode (`-t`) passes only user
arguments to `main`, and `--keyword-lookup` lowers literal one-argument
forms such as `(:params state)` to field reads without changing default
keyword method dispatch.

On the development M2 Pro, the AI-run three-story smoke completed all 450
updates in 3.55 seconds (whole process, including compilation and I/O).
Training loss went from 4.580850 to 0.049501; the checkpoint contained 33
Float32 tensors with 98,304 finite values. This is a tiny-corpus correctness
run, not a throughput benchmark or a generalization result. Use
`build/bender test/fixtures/mps-check-training-checkpoint.ben checkpoint.bin`
to verify the saved fixture. Only unmarshal a checkpoint you trust.

### Selecting a device without editing the model

The older scalar trainer already runs on CPU. The newer ML trainer also
supports CPU execution, but its graph autodiff takes Float64 parameters.
The unchanged `mps_clojuresque.ben` CLI hardcodes MPS Float32. The separate
AI-authored `train-device.ben` entry point reuses its model and training
forms as-is, and prepares the matching parameter dtype before `adam-init`:

```sh
./build/bender experiments/microgpt/train-device.ben corpus.txt cpu.bin cpu 5 2
./build/bender experiments/microgpt/train-device.ben corpus.txt mps.bin mps 5 2
```

`ane-hybrid` is an explicit experiment, **not resident ANE training**.
It keeps graph AD, attention, normalization, loss, Adam, and state on the
CPU. Linear projections and both of their gradient matrix products use
`linalg/ane-matmul` through the private bridge (FP16 computation with
Float32 I/O), then convert back to Float64 for host operations. This is a
real-valued gradient approximation, not a derivative of rounding. A
private bridge error aborts the step; no product is retried on CPU.
A plain `:ane` device is still unsupported. The private framework does not
attest physical ANE execution; `linalg/ane-info` reports `:hardware :unknown`.

Build only in a local, isolated Apple Silicon checkout and keep the private
call in a supervised, time-limited child:

```sh
make -j4 BENDER_ANE=1 all
python3 -c 'import subprocess,sys; sys.exit(subprocess.run(sys.argv[1:],timeout=120).returncode)' \
  ./build/bender experiments/microgpt/train-device.ben corpus.txt ane-hybrid.bin ane-hybrid 5 2
```

The bridge still limits each multiply dimension to 2048, pads each dimension
and bounds its model cache. Benchmarks must include packing and transfers;
this path is experimental and does not imply a speedup over CPU or MPS.

On the development M2 Pro, the agent-run three-update smoke on three short
stories passed on CPU, MPS, and ANE hybrid. The hybrid completed 81 private
matrix products (one cached padded shape); loss went from 4.576721 to
4.392125. All three checkpoints contained 33 finite tensors with 98,304
values. The focused watched `test/fixtures/ane-training-projection.ben`
checks all three projection dispatches and compares the loss, gradients and
Adam update to the same CPU workload. No private evaluation is part of
`test/suite-training-device.ben`.

A supervised full-length run of the same three-story fixture, with 450
updates and batch size 2, finished in 21.332 seconds on the M2 Pro. The
private API completed 12,150 projection products (27 per update, one cached
padded shape); physical hardware remained `:unknown`. First and final
training losses were 4.576721 and 0.052912. The saved checkpoint passed the
Float64 shape and finite-value audit (33 tensors, 98,304 values). This is
neither a speed comparison nor evidence of model generalization. The local
raw receipt is retained under `build/ane-full-training.EGyu5u/` in the
`experiment/ml-ane-training` worktree and includes `SHA256SUMS`.

A follow-up used the same compiled Bender binary, byte-identical model and
corpus, initialization and batch seeds, optimizer, 450 updates, and batch
size 2 in all three modes. All checkpoints passed the shared verifier
`test/fixtures/check-device-training-checkpoint.ben CHECKPOINT DTYPE 450`.

| Policy | Whole-process seconds | Final training loss |
|---|---:|---:|
| CPU f64 | 64.768 | 0.049577 |
| Resident MPS f32 | 1.723 | 0.049565 |
| Private ANE hybrid, f64 host state | 21.332 | 0.052912 |

These are single runs on the same M2 Pro with different numerical policies,
not a repeated benchmark. The ANE result is from the supervised run above;
CPU and MPS were measured later. The matched CPU/MPS logs, summary and
checksum manifest are retained in this worktree at
`build/device-full-parity.Itl4bw/`; the ANE raw artifacts are in the folder
noted above. The launcher selects a backend around the same model forms;
there is no second model implementation.
