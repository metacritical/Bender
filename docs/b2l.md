# Dive into Deep Learning

![Dive into Deep Learning · Bender edition](d2l/cover.jpg)

**Alexander J. Smola** · Second edition

First edition: Aston Zhang, Zachary C. Lipton, Mu Li, and Alexander J. Smola.

**Adapted for Bender by Pankaj Doharey.**

## Preface

How does a program learn a rule you never write down? Start with a few rows of
numbers. By the end of the second chapter you will have trained a model,
tested it on unseen data and seen why a model that fits perfectly can fail.

Start with the [original preface](https://d2l.ai/chapter_preface/index.html)
or choose a chapter in the sidebar. Each chapter includes the full text,
equations, figures and exercises. In each **Try it** example, switch between
**Bender** and **Python** to compare the same calculation in both languages.
In the preface, [Preliminaries](b2l-01.md), [Linear Regression](b2l-02.md),
[Classification](b2l-03.md), [Multilayer Perceptrons](b2l-04.md),
[Computation](b2l-05.md), [Convolutional Neural Networks](b2l-06.md),
[Modern Convolutional Neural Networks](b2l-07.md), [Sequence Models](b2l-08.md),
[Optimization Algorithms](b2l-09.md), [Attention](b2l-10.md),
[Transformers](b2l-11.md), [State Space Models](b2l-12.md) and
[Computational Performance](b2l-13.md) the
notebook cells also have Bender tabs. Download the program from the first
cell of each section. Run it in a fresh directory: the programs write
their own CSV or SVG files. Each section shares definitions across cells.
The regression examples pass a model, data and update function to a
training loop. Section 2.6 uses fewer simulation repetitions to keep the
offline build practical. The code identifies the original sample counts.
Chapter 3 includes a [balanced Fashion-MNIST sample](ml.md#classification)
for training and evaluating a softmax classifier offline.
Chapter 4 reuses the sample for smaller CPU networks and supplies links to
the two competition tables needed for the full house price experiment.
Chapter 5 uses Bender parameter trees and functions to compose layers.
The precision lesson simulates narrow formats with explicit rounding.
The checkpoint lesson restores only files it created and illustrates
replacing a local model's head. The device lesson reports tensor payload
sizes and times supported products including transfers; these sizes
exclude allocator overhead. The examples run without CUDA or Python.
Chapter 6 builds a two-stage LeNet forward pass, then trains a smaller
convolutional classifier on the sample. It uses the same pixel permutation
on training and validation images to measure the effect of spatial locality.
Chapter 7 uses [trainable convolutional blocks](ml.md#convolution-and-pooling)
and 7×7 versions of the images. The short CPU experiments use 50–100
examples per split. Some runs stay close to chance accuracy, so avoid
using those scores to rank the full architectures.
Chapter 8 includes the public-domain text of H. G. Wells's *The Time
Machine* from [D2L](https://d2l-data.s3-accelerate.amazonaws.com/timemachine.txt).
It trains local byte pair vocabularies and character-level recurrent
models on excerpts. The Python panel includes the comparisons with
external tokenizers. See [sequence models](ml.md#sequence-models).
Chapter 9 compares [optimizer updates](ml.md#optimizer-updates) on small
causal Transformers and convolutional classifiers. The language experiments
use Wells in place of WikiText-103. The Airfoil Self-Noise data are from
Brooks, T., Pope, D., & Marcolini, M. (1989), [UCI Machine Learning
Repository](https://doi.org/10.24432/C5VW2C), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The offline copy uses LF line endings.
Chapter 10 trains a token aligner and small copying models, and compares
[attention implementations](ml.md#attention). The positional encoding
experiment fits a readout on fixed attention features. Memory plots show
calculated score storage; the timings measure local CPU execution.
Chapter 11 trains [small Transformers](ml.md#transformers) offline. The
generation examples restore a locally trained character model in place
of the released GPT-2 weights. The image comparison uses 60 images per
split. The routing experiment trains linear experts on next-character
prediction. These short runs illustrate the algorithms; they do not
estimate the performance of the full models in the Python panels.
Chapter 12 trains small [gated networks](ml.md#gated-recurrences) and
compares recurrent and chunked computations. Its state space studies use
real diagonal filters. The selective and hybrid experiments fit classifiers
on fixed features; their scores describe those readouts.
Chapter 13 measures [CPU workers and tensor graphs](ml.md#parallel-training)
and tries Metal and MPS where available. It simulates ring messages and
optimizer sharding locally. Timings on this site describe the build host.
Download a section to measure your own machine.
The original framework notebooks follow their own sequence and include
larger training runs, datasets and hardware requirements. The graphs in
[Calculus](b2l-01.md#1-4-calculus), [Positional Information](b2l-10.md#10-4-positional-information),
[Sentiment Analysis](b2l-19.md#19-1-sentiment-analysis-and-the-dataset) and
[MovieLens](b2l-30.md#30-2-the-movielens-dataset) include downloadable
[Bender plotting examples](ml.md#plotting-data). Switch languages there
to compare the rendered graphs as well as the code.

Use a [current source build](building.md) for the new Tardigrad library.
From the repository root, save a Bender block as `lesson.ben` and run
`BENDER_PATH="$PWD/lib" build/bender lesson.ben` in a POSIX shell.
Run each independent **Try it** block in a fresh process. The short Python counterparts
use Python 3 and PyTorch on CPU. Original notebook cells share state.
To check all pairs from a checkout with PyTorch installed, run
`python3 -B test/ml-book.py ./build/bender --python`. The standard
`make test-ways` target runs all 232 Bender examples and checks the
paired Python syntax.

[Installation](https://d2l.ai/chapter_installation/index.html) ·
[Notation](https://d2l.ai/chapter_notation/index.html) ·
[Introduction](https://d2l.ai/chapter_introduction/index.html)

## Basics

[Part overview](https://d2l.ai/chapter_basics/index.html)

- [1 Preliminaries](b2l-01.md)
  - [1.1 Data Manipulation](b2l-01.md#1-1-data-manipulation)
  - [1.2 Data Preprocessing](b2l-01.md#1-2-data-preprocessing)
  - [1.3 Linear Algebra](b2l-01.md#1-3-linear-algebra)
  - [1.4 Calculus](b2l-01.md#1-4-calculus)
  - [1.5 Automatic Differentiation](b2l-01.md#1-5-automatic-differentiation)
  - [1.6 Probability and Statistics](b2l-01.md#1-6-probability-and-statistics)
- [2 Linear Regression](b2l-02.md)
  - [2.1 Linear Regression](b2l-02.md#2-1-linear-regression)
  - [2.2 Synthetic Data](b2l-02.md#2-2-synthetic-data)
  - [2.3 Linear Regression Implementation from Scratch](b2l-02.md#2-3-linear-regression-implementation-from-scratch)
  - [2.4 Object-Oriented Design for Implementation](b2l-02.md#2-4-object-oriented-design-for-implementation)
  - [2.5 Concise Implementation of Linear Regression](b2l-02.md#2-5-concise-implementation-of-linear-regression)
  - [2.6 Generalization](b2l-02.md#2-6-generalization)
  - [2.7 Weight Decay](b2l-02.md#2-7-weight-decay)
- [3 Linear Classification](b2l-03.md)
- [4 Multilayer Perceptrons](b2l-04.md)
- [5 Computation](b2l-05.md)
- [6 Convolutional Neural Networks](b2l-06.md)
- [7 Modern Convolutional Neural Networks](b2l-07.md)
- [8 Sequence Models](b2l-08.md)

## Advanced

[Part overview](https://d2l.ai/chapter_advanced/index.html)

- [9 Optimization Algorithms](b2l-09.md)
- [10 Attention](b2l-10.md)
- [11 Transformers](b2l-11.md)
- [12 State Space Models](b2l-12.md)
- [13 Computational Performance](b2l-13.md)
- [14 Reinforcement Learning](b2l-14.md)
- [15 Deep Reinforcement Learning](b2l-15.md)
- [16 Generative Adversarial Networks](b2l-16.md)
- [17 Diffusion Models](b2l-17.md)

## Language Models

[Part overview](https://d2l.ai/chapter_language-models/index.html)

- [18 Natural Language Processing: Pretraining](b2l-18.md)
- [19 Natural Language Processing: Applications](b2l-19.md)

## Image Models

[Part overview](https://d2l.ai/chapter_image-models/index.html)

- [20 Computer Vision](b2l-20.md)

## Mathematics for Deep Learning

[Part overview](https://d2l.ai/chapter_mathematics-for-deep-learning/index.html)

- [21 Linear Algebra](b2l-21.md)
- [22 Calculus and Automatic Differentiation](b2l-22.md)
- [23 Optimization](b2l-23.md)
- [24 Probability and Statistical Learning](b2l-24.md)
- [25 Information Theory and Divergences](b2l-25.md)
- [26 Dynamics: Differential Equations and Generative Flows](b2l-26.md)

## Tools for Deep Learning

[Part overview](https://d2l.ai/chapter_tools-for-deep-learning/index.html)

- [27 Tools for Deep Learning](b2l-27.md)

## Attic

[Part overview](https://d2l.ai/chapter_attic/index.html)

- [28 Gaussian Processes](b2l-28.md)
- [29 Hyperparameter Optimization](b2l-29.md)
- [30 Recommender Systems](b2l-30.md)

[References](https://d2l.ai/references.html)

## Sources and permissions

This adaptation of [Dive into Deep Learning](https://d2l.ai/)
follows the [second edition source](https://github.com/smolix/d2l-neu/tree/f22856488ff84247181008a9e532fa8d7b51dcfc).
The reading pages preserve the text and examples published on d2l.ai.
The Bender edition adds labs, converts equations to MathML and replaces
the original navigation and framework tabs. Original figure credits remain with their
authors. The adapted text and illustrations are available under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)
([license text](d2l/LICENSE)); see the [sample code license](d2l/LICENSE-SAMPLECODE).
The book license applies separately from the Bender runtime.

Use `make docs` for the offline reader. A direct `bender doc` build
links the labs to the online readings. To refresh the first two chapters’
supplemental figures and reference cells, run
`python3 tools/book-assets.py /path/to/d2l-neu` from the Bender checkout.
The importer reads the pinned Git revision and normalizes whitespace.
It does not execute the book’s notebooks.

Pankaj Doharey directed the adaptation. The new teaching material, code,
cover design and mascot were AI-authored by OpenAI GPT-6.3 Astra.
The cover adapts the [second edition’s Neuschwanstein painting](https://github.com/smolix/d2l-neu/blob/f22856488ff84247181008a9e532fa8d7b51dcfc/static/cover/expressionist-neuschwanstein.png)
with underwater lighting, illustrated koi and new typography.
