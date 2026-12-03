# Runtime backend comparison on a 24-operation leaf

AI-authored screen on arm64 macOS. The ordinary native AOT image creates a
numeric Horner function through `eval` at runtime. Every backend passed the
same value oracle and retired the same number of native invocations. This
test includes eight balanced launch blocks per case.

| Selected backend | Compile + publish, warm-case median | Steady 200,000 calls | Whole process, seven batches |
|---|---:|---:|---:|
| Off | — | 25.05 ms | 183.6 ms |
| Direct ARM64 | 0.0074 ms | 10.03 ms | 76.8 ms |
| TinyCC | 0.54 ms | 23.64 ms | 172.9 ms |
| Clang dylib | 519.6 ms | 13.01 ms | 645.7 ms |

On the short 2,048-call run, process medians were 10.0 ms off, 10.1 ms ARM64,
14.3 ms TinyCC, and 545.8 ms Clang. The timers distinguish AOT build, backend
compilation/publication, first batch, steady batches and total process.
Clang here is the temporary-dylib AOT image backend, not the separately
cacheable `bender-jit` command. TinyCC has no optimizing code generator
comparable to Clang's; both C backends also copy the leaf's live numeric slots
across a small C ABI. Neither result is an estimate for other kernels.

[Raw measurements](backend-screen.json). This is not a Julia microbenchmark
score and does not change the comparable eight-row parity gate.

```sh
python3 -I bench/micro/desktop-jit/backend-screen.py build/jit-screen \
    --tinycc build/jit-tinycc/src/libtcc.a
```
