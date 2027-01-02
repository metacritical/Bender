`ml/linear` is built in. It applies weights you already have.
To learn weights from observations, import the library once:

```bender
(import bender.ml :as ml)
```

This adds `ml/fit-linear`, `ml/mse`, `ml/fit-mean`, `ml/impute` and `ml/tokenize` to
the familiar operations. You can also choose `:as model` and call
`model/fit-linear`. The [ML Book](b2l.md) uses the first spelling.
For neural networks use `(import bender.dl :as dl)`. Operations such as
`dl/relu` share their implementation with the older `ml/relu`.
For explicit backward passes and gradient descent, see
[Tardigrad](b2l-01.md#1-5-automatic-differentiation).
