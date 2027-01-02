# Dive into Deep Learning

![Dive into Deep Learning · Bender edition](d2l/cover.svg)

**Alexander J. Smola** · Second edition

First edition: Aston Zhang, Zachary C. Lipton, Mu Li, and Alexander J. Smola.

**Adapted for Bender by Pankaj Doharey.**

## Preface

How does a program learn a rule you never write down? Start with a few rows of
numbers. By the end of the second chapter you will have trained a model,
tested it on unseen data and seen why a model that fits perfectly can fail.

Each section pairs a Python experiment with a Bender program. Predict the
answer before you run either version. When the answers differ, check shapes,
units and the definition of the loss before changing the learning rate.

Use a [current source build](building.md) for the new Tardigrad library.
From the repository root, save a Bender block as `lesson.ben` and run
`BENDER_PATH="$PWD/lib" build/bender lesson.ben` in a POSIX shell.
Run the corresponding Python block with Python 3 and PyTorch on CPU.
The paired examples are independent, so you can start each in a fresh process.
To check all pairs from a checkout with PyTorch installed, run
`python3 -B test/ml-book.py ./build/bender --python`. The standard
`make test-ways` target runs the Bender examples and checks Python syntax.

## Basics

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

## Sources and permissions

This abridged adaptation of [Dive into Deep Learning](https://d2l.ai/)
follows the [second edition source](https://github.com/smolix/d2l-neu/tree/f22856488ff84247181008a9e532fa8d7b51dcfc).
The Bender edition changes the explanations, adds paired experiments
and uses the Bender site layout. Original figure credits remain with their
authors. The adapted text and illustrations are available under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)
([license text](d2l/LICENSE)); see the [sample code license](d2l/LICENSE-SAMPLECODE).
The book license applies separately from the Bender runtime.

To refresh the local figures and reference cells, run
`python3 tools/book-assets.py /path/to/d2l-neu` from the Bender checkout.
The importer reads the pinned Git revision and normalizes whitespace.
It does not execute the book’s notebooks.

Pankaj Doharey directed the adaptation. The new teaching material, code,
cover and mascot were AI-authored by OpenAI GPT-6.3 Astra.
