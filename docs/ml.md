# Tensors and machine learning

Start with [five runnable ML tutorials](ml-tutorials.md). Learn a
temperature conversion from five readings, check the gradient numerically,
then use cross-entropy and Adam to train a two-layer classifier.

Import the registered library names `bender.math.linalg` and `bender.ml`:

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def a (la/from-array [1 -2 -3 4] 2 2 :dtype :f32))
(def p (la/matmul a (la/eye 2 :dtype :f32)))
(la/to-array (ml/relu p))  # => @[1 0 0 4]
```

These AI-authored namespace modules point to the existing engine, not
separate implementations. Existing unimported `linalg/` and `ml/` names
still work. New code should use explicit imports; `:as` chooses the call-site
prefix. Use `bender -m "$PWD/lib" script.ben` from the repository or import
directly after a normal Make or Meson install.

| Namespace | Where new APIs belong |
|---|---|
| `bender.math.linalg` | Tensors, algebra, graph evaluation and differentiation, and device selection for those operations. |
| `bender.math.*` | Space for other math libraries. This change does not add an umbrella module. |
| `bender.ml` | Model operations, losses, parameter-tree gradients, optimizers, training, and ML-specific data and reporting helpers. |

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
  supported tensor device. `ml/compile-step` also has an experimental
  `:ane-hybrid` policy; state and non-projection work stay on CPU. A successful
  private call is not proof of physical ANE execution.
- **CUDA:** Capability metadata only; there is no CUDA execution backend yet.

UI rendering is separate from compute. `bender.ui` is an empty namespace
reserved for future widget work.
