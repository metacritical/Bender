# CPU language gaps with Bender's loop JIT

AI-run measurement: bender (repo build) 766ed4f10 [bender-loop-jit]. Positive gaps mean Bender took more time. Fresh measurements are shown in milliseconds. The Bender source columns use the same build and automatic leaf JIT; the loop setting is the difference. Verified native AOT is a separate control.

3 original blocks in the warm micro panel. This snapshot covers warm micros and the matrix companion; the larger CPU suites are separate measurements. This is a local screen; CPU parity is not qualified on a quiet host.

## Reviewed CPU totals

Totals sum one median per shared program. Extended and Game totals use each peer's reviewed logical-work subset. The warm micro totals use the stock ports, including their known work differences.

| Suite | Peer | Rows | Bender loop JIT ms | Peer ms | Gap ms |
|---|---:|---:|---:|---:|---:|
| Warm micros | julia | 8 | 114.214 | 56.724 | +57.490 |
| Warm micros excluding matrix multiply | julia | 7 | 21.329 | 14.169 | +7.160 |
| Warm micros | c | 8 | 114.214 | 58.794 | +55.420 |
| Warm micros excluding matrix multiply | c | 7 | 21.329 | 15.507 | +5.822 |
| Warm micros | rust | 8 | 114.214 | 54.317 | +59.897 |
| Warm micros excluding matrix multiply | rust | 7 | 21.329 | 10.489 | +10.840 |
| Warm micros | sbcl | 8 | 114.214 | 6,462.108 | −6,347.894 |
| Warm micros excluding matrix multiply | sbcl | 7 | 21.329 | 155.638 | −134.309 |

## Warm micros

Warm time reported inside each process. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl |
|---|---:|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 0.4980 | 0.4890 | 0.0340 | 0.0246 (+0.4734) | 0.0193 (+0.4787) | 0.0185 (+0.4795) | 0.0400 (+0.4580) |
| parse_integers | 0.0770 | 0.0750 | 0.0650 | 0.0432 (+0.0338) | 0.0596 (+0.0174) | 0.0312 (+0.0458) | 0.0870 (−0.0100) |
| userfunc_mandelbrot | 0.1000 | 0.3790 | 0.0480 | 0.0421 (+0.0579) | 0.0410 (+0.0590) | 0.0393 (+0.0607) | 0.0480 (+0.0520) |
| recursion_quicksort | 1.920 | 1.887 | 0.3710 | 0.2540 (+1.666) | 0.2558 (+1.664) | 0.2528 (+1.667) | 0.3150 (+1.605) |
| iteration_pi_sum | 5.249 | 45.666 | 4.478 | 4.477 (+0.7723) | 4.631 (+0.6180) | 4.687 (+0.5616) | 4.535 (+0.7140) |
| matrix_statistics | 4.084 | 4.083 | 3.966 | 3.445 (+0.6394) | 2.215 (+1.869) | 2.701 (+1.383) | 144.314 (−140.230) |
| matrix_multiply | 92.885 | 94.322 | 93.288 | 42.555 (+50.330) | 43.287 (+49.598) | 43.828 (+49.057) | 6,306.470 (−6,213.585) |
| print_to_file | 9.401 | 8.838 | 5.297 | 5.884 (+3.517) | 8.285 (+1.116) | 2.759 (+6.642) | 6.299 (+3.102) |
| matrix_statistics_loops | 841.033 | 781.093 | 61.006 | — | — | — | — |

## Apple matrix hardware

Same 1000×1000 Float32 operands; Bender CPU requests 8 workers. The Julia CPU reference uses 1 worker in a separate retry. Bender's Float64 fallback promotes the operands. Device-resident timing excludes upload and readback, while transfer-inclusive results include both. First call excludes process startup. This is separate from the stock Float64 matrix row.

| Backend | Boundary | First ms | Warm median ms | Δ vs Julia prebuilt f32 CPU, ms | Max scaled error |
|---|---:|---:|---:|---:|---:|
| julia | Timed out after 120 seconds | — | — | — | — |
| julia-mps | not run: no verified Metal.jl MPS arm in this panel | — | — | — | — |
| julia-ane | not run: no verified Julia ANE arm | — | — | — | — |
| cpu | prebuilt-f64 | 18.126 | 14.698 | — | 0 |
| cpu | prebuilt-f32 | 25.461 | 26.800 | +4.092 | 2.1713648e-06 |
| metal | resident-f32 | 6.981 | 6.704 | −16.004 | 2.1713648e-06 |
| metal | upload-matmul-download-f32 | 19.569 | 16.461 | −6.247 | 2.1713648e-06 |
| mps | resident-f32 | 20.532 | 2.010 | −20.698 | 2.1713648e-06 |
| mps | upload-matmul-download-f32 | 6.679 | 5.277 | −17.431 | 2.1713648e-06 |
| ane | not run: private prototype requires --ane-bender PATH | — | — | — | — |
| Julia retry (1 worker(s)) | prebuilt-f32 | 22.190 | 22.708 | +0.0000 | 1.0612818e-06 |
