# CPU language gaps with Bender's loop JIT

AI-run measurement: bender (repo build) ccdb102e0 [bender-loop-jit]. Positive gaps mean Bender took more time. Fresh measurements are shown in milliseconds. The Bender source columns use the same build and automatic leaf JIT; the loop setting is the difference. Verified native AOT is a separate control.

3 original blocks in the micro and extended panels. Game uses 3 original blocks; its CPU sampler flagged 27/27 timed blocks. This is a local screen; CPU parity is not qualified on a quiet host.

## Reviewed CPU totals

Totals sum one median per shared program. Extended and Game totals use each peer's reviewed logical-work subset. The warm micro totals use the stock ports, including their known work differences.

| Suite | Peer | Rows | Bender loop JIT ms | Peer ms | Loop JIT gap ms | Bender native AOT ms | AOT gap ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Warm micros | julia | 8 | 114.010 | 56.250 | +57.760 | 108.503 | +52.253 |
| Warm micros excluding matrix multiply | julia | 7 | 21.132 | 14.154 | +6.978 | 14.463 | +0.3093 |
| Warm micros | c | 8 | 114.010 | 58.720 | +55.290 | 108.503 | +49.783 |
| Warm micros excluding matrix multiply | c | 7 | 21.132 | 15.938 | +5.194 | 14.463 | −1.475 |
| Warm micros | rust | 8 | 114.010 | 54.411 | +59.599 | 108.503 | +54.092 |
| Warm micros excluding matrix multiply | rust | 7 | 21.132 | 10.757 | +10.375 | 14.463 | +3.706 |
| Warm micros | sbcl | 8 | 114.010 | 6,480.303 | −6,366.293 | 108.503 | −6,371.800 |
| Warm micros excluding matrix multiply | sbcl | 7 | 21.132 | 159.035 | −137.903 | 14.463 | −144.572 |
| Extended | julia | 6 | 54,191.740 | 4,576.799 | +49,614.940 | 9,137.531 | +4,560.732 |
| Extended | c | 8 | 59,481.479 | 1,969.828 | +57,511.651 | 10,313.093 | +8,343.265 |
| Extended | rust | 6 | 64,732.657 | 1,553.040 | +63,179.617 | 5,074.250 | +3,521.210 |
| Extended | sbcl | 8 | 71,494.194 | 4,189.155 | +67,305.038 | 10,940.828 | +6,751.673 |
| Benchmarks Game | julia | 7 | 110,801.368 | 5,911.896 | +104,889.472 | 6,263.098 | +351.203 |
| Benchmarks Game | c | 4 | 6,435.821 | 749.150 | +5,686.671 | 2,618.413 | +1,869.263 |
| Benchmarks Game | rust | 8 | 112,122.335 | 2,459.546 | +109,662.789 | 6,994.101 | +4,534.555 |
| Benchmarks Game | sbcl-best | 8 | 112,122.335 | 4,587.308 | +107,535.027 | 6,994.101 | +2,406.793 |

## Warm micros

Warm time reported inside each process. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl |
|---|---:|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 0.4570 | 0.4550 | 0.0340 | 0.0246 (+0.4324) | 0.0196 (+0.4374) | 0.0191 (+0.4379) | 0.0400 (+0.4170) |
| parse_integers | 0.0720 | 0.0720 | 0.0690 | 0.0444 (+0.0276) | 0.0623 (+0.0097) | 0.0319 (+0.0401) | 0.0900 (−0.0180) |
| userfunc_mandelbrot | 0.1030 | 0.3680 | 0.0490 | 0.0423 (+0.0607) | 0.0410 (+0.0620) | 0.0400 (+0.0630) | 0.0500 (+0.0530) |
| recursion_quicksort | 1.813 | 1.841 | 0.3650 | 0.2648 (+1.548) | 0.2611 (+1.552) | 0.2598 (+1.553) | 0.3300 (+1.483) |
| iteration_pi_sum | 5.379 | 41.945 | 4.629 | 4.607 (+0.7722) | 4.793 (+0.5861) | 4.772 (+0.6067) | 4.625 (+0.7540) |
| matrix_statistics | 4.082 | 4.104 | 4.106 | 3.272 (+0.8101) | 2.310 (+1.772) | 2.764 (+1.318) | 147.521 (−143.439) |
| matrix_multiply | 92.878 | 93.234 | 94.040 | 42.096 (+50.782) | 42.783 (+50.095) | 43.654 (+49.224) | 6,321.268 (−6,228.390) |
| print_to_file | 9.226 | 8.864 | 5.211 | 5.899 (+3.327) | 8.451 (+0.7750) | 2.870 (+6.356) | 6.379 (+2.847) |
| matrix_statistics_loops | 784.724 | 738.827 | 61.743 | — | — | — | — |

## Extended

Whole process, including startup. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl |
|---|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 1,298.374 | 1,284.909 | 733.769 | 370.349 (+928.025) | 243.623 (+1,054.751) | 309.492 (+988.882) | 386.358 (+912.016) |
| merkletrees | 1,519.993 | 1,500.872 | 919.791 | 496.456 (+1,023.537) | 333.224 (+1,186.769) | 323.041 (+1,196.952) | 227.662 (+1,292.331) |
| nbody | 15,508.971 | 15,321.655 | 1,233.195 | 1,171.793 (+14,337.178) | 330.727 (+15,178.244) | 248.118 (+15,260.853) | 460.780 (+15,048.191) |
| spectral-norm | 23,849.837 | 23,426.531 | 356.042 | 885.367 (+22,964.470) | 285.960 (+23,563.877) | 289.658 (+23,560.179) | — |
| fannkuch-redux | 3,496.256 | 2,917.689 | 605.460 | 582.477 (+2,913.779) | 175.410 (+3,320.846) | 152.578 (+3,343.678) | — |
| nsieve | 1,793.483 | 3,110.448 | 570.102 | 713.812 (+1,079.671) | 248.655 (+1,544.828) | 261.752 (+1,531.731) | 905.577 (+887.906) |
| lru | 5,826.100 | 5,635.551 | 5,082.709 | 967.009 (+4,859.091) | 336.247 (+5,489.853) | 533.378 (+5,292.722) | 1,029.122 (+4,796.978) |
| coro-prime-sieve | 187.030 | 179.159 | 185.599 | 31,505.560 (−31,318.530) | 14.283 (+172.747) | 213.482 (−26.452) | 39.147 (+147.883) |
| json-serde | 935.437 | 917.175 | 783.869 | 939.466 (−4.030) | 211.136 (+724.301) | 99.998 (+835.438) | 319.348 (+616.089) |
| sha256 | 36,366.991 | 36,297.982 | 1,278.731 | 850.904 (+35,516.087) | 197.665 (+36,169.326) | 203.826 (+36,163.165) | 409.800 (+35,957.191) |
| opensimplex | 8,244.845 | 8,207.393 | 338.662 | 952.615 (+7,292.230) | 223.867 (+8,020.978) | 206.810 (+8,038.035) | 450.509 (+7,794.336) |

## Benchmarks Game

Whole process, including startup. Peer cells show `ms (Bender loop JIT minus peer, ms)`.

| Program | Bender loop JIT | Bender loop off | Bender native AOT | julia | c | rust | sbcl-best |
|---|---:|---:|---:|---:|---:|---:|---:|
| fasta | 1,109.829 | 1,048.622 | 948.062 | 998.489 (+111.340) | 133.362 (+976.467) | 132.881 (+976.947) | 128.551 (+981.278) |
| binary-trees | 1,320.967 | 1,320.290 | 731.003 | 399.945 (+921.022) | 234.819 (+1,086.148) | 293.679 (+1,027.288) | 131.581 (+1,189.386) |
| mandelbrot | 558.846 | 1,598.763 | 296.434 | 295.226 (+263.619) | 185.080 (+373.765) | 182.373 (+376.472) | 186.019 (+372.826) |
| revcomp | 239.594 | 238.261 | 293.876 | 290.780 (−51.186) | 188.806 (+50.788) | 20.954 (+218.641) | 77.779 (+161.815) |
| k-nucleotide | 1,543.426 | 1,522.324 | 1,922.465 | 1,142.466 (+400.960) | 201.379 (+1,342.047) | 254.539 (+1,288.887) | 1,978.139 (−434.713) |
| regex-redux | 1,123.503 | 1,125.685 | 1,128.072 | 546.085 (+577.419) | 1,373.879 (−250.376) | 319.067 (+804.437) | 650.923 (+472.581) |
| nbody | 9,712.907 | 9,586.388 | 810.640 | 782.617 (+8,930.290) | 263.913 (+9,448.993) | 249.380 (+9,463.527) | 315.619 (+9,397.288) |
| spectralnorm | 93,871.337 | 91,765.163 | 1,346.150 | 1,879.338 (+91,991.999) | 1,144.278 (+92,727.059) | 1,135.638 (+92,735.699) | 1,509.142 (+92,362.195) |
| fannkuch | 3,765.430 | 3,075.174 | 645.471 | 522.980 (+3,242.450) | 192.163 (+3,573.268) | 190.102 (+3,575.329) | 260.477 (+3,504.953) |

## Apple matrix hardware

Same 1000×1000 Float32 operands; Bender CPU requests 8 workers. The Julia CPU reference uses 1 worker. Bender's Float64 fallback promotes the operands. Device-resident timing excludes upload and readback, while transfer-inclusive results include both. First call excludes process startup. This is separate from the stock Float64 matrix row.

| Backend | Boundary | First ms | Warm median ms | Δ vs Julia prebuilt f32 CPU, ms | Max scaled error |
|---|---:|---:|---:|---:|---:|
| julia | prebuilt-f32 | 22.026 | 21.239 | +0.0000 | 1.0612818e-06 |
| julia-mps | not run: no verified Metal.jl MPS arm in this panel | — | — | — | — |
| julia-ane | not run: no verified Julia ANE arm | — | — | — | — |
| cpu | prebuilt-f64 | 19.843 | 14.417 | — | 0 |
| cpu | prebuilt-f32 | 28.195 | 27.887 | +6.648 | 2.1713648e-06 |
| metal | resident-f32 | 16.939 | 11.345 | −9.894 | 2.1713648e-06 |
| metal | upload-matmul-download-f32 | 19.427 | 16.508 | −4.731 | 2.1713648e-06 |
| mps | resident-f32 | 17.115 | 2.002 | −19.237 | 2.1713648e-06 |
| mps | upload-matmul-download-f32 | 4.879 | 4.666 | −16.573 | 2.1713648e-06 |
| ane | not run: private prototype requires --ane-bender PATH | — | — | — | — |
