# MPSGraph training feasibility probes

These AI-authored standalone probes are not Bender compiler or runtime tests.
They use public Apple frameworks and require a supported Metal device.

```sh
xcrun clang -fobjc-arc -Wall -Wextra -Werror -O2 \
  bench/micro/mps-training/norm-probe.m \
  -framework Foundation -framework Metal -framework MetalPerformanceShaders \
  -framework MetalPerformanceShadersGraph -o build/mps-norm-probe
build/mps-norm-probe
```

The normalization probe specializes one Level0 executable with two distinct
same-shape input placeholders. It derives buffer order from executable tensor
identities, supplies separate private output buffers, and chains both results
into a second invocation. Its only downloads are the two final checks. It
checks a zero row, a nonuniform row, and a deliberately distinct residual.
It exits 77 if macOS 13 or a supported device is unavailable. The probe does
not attest placement of every operation inside Apple's runtime and does not
show that the unchanged MicroGPT training entry point can execute.

The `loss-probe.m` uses the same framework flags. It checks a masked
cross-entropy on two positions with one valid target and nonfinite masked
logits. On the development Mac, differentiating the selected fused loss
through the graph returned zero for the active gradients. The probe instead
constructs the **explicit** softmax-minus-labels pullback and selects zero
for masked positions. That graph matches the analytic loss and gradient.
This is a one-valid-target numerical probe, not a full loss lowering or a
claim that vendor automatic differentiation fails in general.
