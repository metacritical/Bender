# CPU language gaps with Bender's loop JIT

AI-run measurement: bender (repo build) 766ed4f10 [bender-loop-jit]. Positive gaps mean Bender took more time. Fresh measurements are shown in milliseconds. The Bender source columns use the same build and automatic leaf JIT; the loop setting is the difference. Verified native AOT is a separate control.

3 original blocks in the micro and extended panels. Game uses 3 original blocks; its CPU sampler flagged 27/27 timed blocks. This is a local screen; CPU parity is not qualified on a quiet host.

## Reviewed CPU totals

Totals sum one median per shared program. Extended and Game totals use each peer's reviewed logical-work subset. The warm micro totals use the stock ports, including their known work differences.

| Suite | Peer | Rows | Bender loop JIT ms | Peer ms | Loop JIT gap ms | Bender native AOT ms | AOT gap ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Warm micros | julia | 8 | 114.214 | 56.724 | +57.490 | 107.547 | +50.823 |
| Warm micros excluding matrix multiply | julia | 7 | 21.329 | 14.169 | +7.160 | 14.259 | +0.0900 |
| Warm micros | c | 8 | 114.214 | 58.794 | +55.420 | 107.547 | +48.753 |
| Warm micros excluding matrix multiply | c | 7 | 21.329 | 15.507 | +5.822 | 14.259 | −1.248 |
| Warm micros | rust | 8 | 114.214 | 54.317 | +59.897 | 107.547 | +53.230 |
| Warm micros excluding matrix multiply | rust | 7 | 21.329 | 10.489 | +10.840 | 14.259 | +3.770 |
| Warm micros | sbcl | 8 | 114.214 | 6,462.108 | −6,347.894 | 107.547 | −6,354.561 |
| Warm micros excluding matrix multiply | sbcl | 7 | 21.329 | 155.638 | −134.309 | 14.259 | −141.379 |
| Extended | julia | 6 | 61,271.922 | 8,413.715 | +52,858.207 | 9,848.321 | +1,434.606 |
| Extended | c | 8 | 67,167.900 | 2,096.889 | +65,071.011 | 11,131.120 | +9,034.230 |
| Extended | rust | 6 | 73,763.539 | 1,685.891 | +72,077.648 | 5,596.982 | +3,911.092 |
| Extended | sbcl | 8 | 81,177.114 | 4,794.991 | +76,382.123 | 11,827.974 | +7,032.983 |
| Benchmarks Game | julia | 7 | 122,901.262 | 9,040.028 | +113,861.234 | 6,844.757 | −2,195.271 |
| Benchmarks Game | c | 4 | 7,002.309 | 785.075 | +6,217.234 | 2,879.757 | +2,094.682 |
| Benchmarks Game | rust | 8 | 124,545.125 | 2,634.180 | +121,910.945 | 7,678.203 | +5,044.023 |
| Benchmarks Game | sbcl-best | 8 | 124,545.125 | 5,195.172 | +119,349.953 | 7,678.203 | +2,483.032 |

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

## Extended

Whole process, including startup. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl |
|---|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 1,459.952 | 1,443.829 | 797.988 | 783.132 (+676.820) | 243.608 (+1,216.344) | 323.387 (+1,136.565) | 444.754 (+1,015.198) |
| merkletrees | 1,659.050 | 1,708.290 | 1,025.883 | 1,120.138 (+538.912) | 336.615 (+1,322.435) | 344.336 (+1,314.714) | 281.553 (+1,377.497) |
| nbody | 17,941.692 | 18,001.640 | 1,359.874 | 1,579.500 (+16,362.192) | 338.310 (+17,603.382) | 259.016 (+17,682.676) | 497.197 (+17,444.495) |
| spectral-norm | 26,500.217 | 25,865.152 | 440.840 | 1,235.754 (+25,264.463) | 302.150 (+26,198.067) | 311.318 (+26,188.899) | — |
| fannkuch-redux | 3,932.479 | 3,180.997 | 663.020 | 1,310.008 (+2,622.471) | 188.210 (+3,744.269) | 151.512 (+3,780.967) | — |
| nsieve | 1,963.500 | 3,625.836 | 619.779 | 1,025.362 (+938.138) | 285.922 (+1,677.577) | 318.806 (+1,644.694) | 1,013.730 (+949.769) |
| lru | 6,207.157 | 6,354.347 | 5,377.660 | 1,721.862 (+4,485.295) | 343.280 (+5,863.877) | 558.715 (+5,648.442) | 1,242.221 (+4,964.936) |
| coro-prime-sieve | 225.928 | 254.975 | 210.398 | 34,238.938 (−34,013.010) | 27.288 (+198.640) | 231.077 (−5.149) | 62.567 (+163.361) |
| json-serde | 1,206.418 | 1,201.042 | 853.332 | 1,915.745 (−709.327) | 239.870 (+966.548) | 131.891 (+1,074.527) | 378.885 (+827.533) |
| sha256 | 41,704.403 | 41,872.411 | 1,405.980 | 1,334.236 (+40,370.167) | 210.589 (+41,493.814) | 220.214 (+41,484.189) | 477.295 (+41,227.108) |
| opensimplex | 9,034.942 | 9,052.550 | 387.478 | 1,538.602 (+7,496.340) | 248.796 (+8,786.146) | 220.132 (+8,814.810) | 459.356 (+8,575.586) |

## Benchmarks Game

Whole process, including startup. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl-best |
|---|---:|---:|---:|---:|---:|---:|---:|
| fasta | 1,167.411 | 1,145.675 | 1,038.603 | 1,578.173 (−410.761) | 129.855 (+1,037.556) | 128.279 (+1,039.132) | 185.681 (+981.730) |
| binary-trees | 1,643.863 | 1,515.338 | 833.447 | 1,155.371 (+488.492) | 289.042 (+1,354.821) | 332.403 (+1,311.460) | 230.441 (+1,413.423) |
| mandelbrot | 607.899 | 1,719.827 | 288.076 | 1,094.816 (−486.917) | 181.818 (+426.080) | 182.752 (+425.147) | 234.539 (+373.360) |
| revcomp | 291.369 | 290.885 | 345.469 | 558.710 (−267.342) | 184.114 (+107.254) | 24.226 (+267.143) | 129.837 (+161.532) |
| k-nucleotide | 1,883.022 | 1,871.716 | 2,212.322 | 1,951.633 (−68.610) | 240.382 (+1,642.640) | 292.975 (+1,590.047) | 2,241.027 (−358.004) |
| regex-redux | 1,156.534 | 1,218.964 | 1,244.191 | 1,265.685 (−109.151) | 1,419.868 (−263.334) | 348.132 (+808.402) | 718.594 (+437.940) |
| nbody | 11,363.699 | 11,186.508 | 877.022 | 1,525.637 (+9,838.062) | 282.715 (+11,080.985) | 239.278 (+11,124.421) | 346.249 (+11,017.450) |
| spectralnorm | 103,688.196 | 101,066.897 | 1,421.026 | 1,835.328 (+101,852.868) | 1,192.631 (+102,495.565) | 1,201.540 (+102,486.656) | 1,590.436 (+102,097.759) |
| fannkuch | 3,899.665 | 3,237.295 | 662.239 | 495.732 (+3,403.934) | 182.063 (+3,717.602) | 232.727 (+3,666.938) | 236.962 (+3,662.703) |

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
