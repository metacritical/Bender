# Julia micro-benchmark language panel

Single thread; median over 5 process run(s); each row is the minimum of the in-process repetitions the port reports. INVALID = flagged measurement, excluded from ratios.

### Median ms

| row | julia | c | rust | zig | swift | sbcl | javascript | luajit | python | java | haxe | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| recursion_fibonacci | 0.0246 | 0.0192 | 0.0186 | 0.0192 | INVALID | 0.0400 | 0.0447 | 0.0430 | 0.7442 | 0.0467 | 0.0172 | 0.4870 | 0.4880 | 0.4780 | 0.4940 | 0.0320 | 0.0330 |
| parse_integers | 0.0432 | 0.0601 | 0.0311 | 0.0580 | 0.0650 | 0.0870 | 0.2158 | 0.0610 | 0.4537 | 0.2144 | 12.394 | 0.0750 | 0.0730 | 0.0740 | 0.0750 | 0.0750 | 0.0760 |
| userfunc_mandelbrot | 0.0409 | 0.0391 | 0.0383 | 0.0381 | 0.0398 | 0.0470 | 0.1144 | 0.0770 | 2.788 | 0.0632 | 0.0432 | 0.3900 | 0.3930 | 0.3950 | 0.3950 | 0.0480 | 0.0480 |
| recursion_quicksort | 0.2591 | 0.2499 | 0.2527 | 0.2480 | 0.2799 | 0.3240 | 0.3948 | 0.3560 | 8.924 | 0.4851 | 0.3259 | 1.809 | 1.831 | 1.826 | 1.817 | 1.140 | 1.179 |
| iteration_pi_sum | 4.451 | 4.634 | 4.612 | 4.454 | 4.538 | 4.477 | 4.604 | 4.521 | 243.1 | 4.487 | 4.591 | 43.614 | 44.198 | 44.319 | 43.839 | 4.495 | 4.492 |
| matrix_statistics | 3.344 | 2.222 | 2.706 | 1.961 | 3.789 | 141.0 | 32.155 | 5.055 | 18.457 | 12.145 | 24.335 | 2.818 | 2.727 | 2.775 | 2.786 | 2.779 | 2.762 |
| matrix_multiply | 41.957 | 42.920 | 42.987 | 43.883 | 47.995 | 6054.4 | 1105.0 | 47.167 | 12.321 | 137.3 | 857.8 | 20.837 | 20.676 | 21.017 | 21.151 | 20.857 | 21.086 |
| print_to_file | 5.802 | 8.186 | 2.726 | 8.236 | 11.201 | 6.309 | 4.080 | 5.325 | 29.614 | 7.656 | 387.4 | 10.716 | 10.856 | 11.012 | 10.916 | 11.927 | 11.899 |

### Ratio to C (<1 faster than C)

| row | julia | c | rust | zig | swift | sbcl | javascript | luajit | python | java | haxe | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| recursion_fibonacci | 1.28 | 1.00 | 0.97 | 1.00 | n/a | 2.09 | 2.33 | 2.24 | 38.80 | 2.43 | 0.90 | 25.39 | 25.44 | 24.92 | 25.76 | 1.67 | 1.72 |
| parse_integers | 0.72 | 1.00 | 0.52 | 0.96 | 1.08 | 1.45 | 3.59 | 1.01 | 7.55 | 3.57 | 206.15 | 1.25 | 1.21 | 1.23 | 1.25 | 1.25 | 1.26 |
| userfunc_mandelbrot | 1.05 | 1.00 | 0.98 | 0.98 | 1.02 | 1.20 | 2.93 | 1.97 | 71.29 | 1.62 | 1.10 | 9.97 | 10.05 | 10.10 | 10.10 | 1.23 | 1.23 |
| recursion_quicksort | 1.04 | 1.00 | 1.01 | 0.99 | 1.12 | 1.30 | 1.58 | 1.42 | 35.72 | 1.94 | 1.30 | 7.24 | 7.33 | 7.31 | 7.27 | 4.56 | 4.72 |
| iteration_pi_sum | 0.96 | 1.00 | 1.00 | 0.96 | 0.98 | 0.97 | 0.99 | 0.98 | 52.47 | 0.97 | 0.99 | 9.41 | 9.54 | 9.56 | 9.46 | 0.97 | 0.97 |
| matrix_statistics | 1.50 | 1.00 | 1.22 | 0.88 | 1.71 | 63.47 | 14.47 | 2.28 | 8.31 | 5.47 | 10.95 | 1.27 | 1.23 | 1.25 | 1.25 | 1.25 | 1.24 |
| matrix_multiply | 0.98 | 1.00 | 1.00 | 1.02 | 1.12 | 141.06 | 25.75 | 1.10 | 0.29 | 3.20 | 19.99 | 0.49 | 0.48 | 0.49 | 0.49 | 0.49 | 0.49 |
| print_to_file | 0.71 | 1.00 | 0.33 | 1.01 | 1.37 | 0.77 | 0.50 | 0.65 | 3.62 | 0.94 | 47.32 | 1.31 | 1.33 | 1.35 | 1.33 | 1.46 | 1.45 |

### Ratio to Julia

| row | julia | c | rust | zig | swift | sbcl | javascript | luajit | python | java | haxe | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| recursion_fibonacci | 1.00 | 0.78 | 0.75 | 0.78 | n/a | 1.62 | 1.82 | 1.75 | 30.22 | 1.90 | 0.70 | 19.78 | 19.82 | 19.41 | 20.06 | 1.30 | 1.34 |
| parse_integers | 1.00 | 1.39 | 0.72 | 1.34 | 1.50 | 2.01 | 4.99 | 1.41 | 10.49 | 4.96 | 286.56 | 1.73 | 1.69 | 1.71 | 1.73 | 1.73 | 1.76 |
| userfunc_mandelbrot | 1.00 | 0.96 | 0.94 | 0.93 | 0.97 | 1.15 | 2.80 | 1.88 | 68.13 | 1.54 | 1.05 | 9.53 | 9.61 | 9.65 | 9.65 | 1.17 | 1.17 |
| recursion_quicksort | 1.00 | 0.96 | 0.98 | 0.96 | 1.08 | 1.25 | 1.52 | 1.37 | 34.44 | 1.87 | 1.26 | 6.98 | 7.07 | 7.05 | 7.01 | 4.40 | 4.55 |
| iteration_pi_sum | 1.00 | 1.04 | 1.04 | 1.00 | 1.02 | 1.01 | 1.03 | 1.02 | 54.63 | 1.01 | 1.03 | 9.80 | 9.93 | 9.96 | 9.85 | 1.01 | 1.01 |
| matrix_statistics | 1.00 | 0.66 | 0.81 | 0.59 | 1.13 | 42.17 | 9.62 | 1.51 | 5.52 | 3.63 | 7.28 | 0.84 | 0.82 | 0.83 | 0.83 | 0.83 | 0.83 |
| matrix_multiply | 1.00 | 1.02 | 1.02 | 1.05 | 1.14 | 144.30 | 26.34 | 1.12 | 0.29 | 3.27 | 20.45 | 0.50 | 0.49 | 0.50 | 0.50 | 0.50 | 0.50 |
| print_to_file | 1.00 | 1.41 | 0.47 | 1.42 | 1.93 | 1.09 | 0.70 | 0.92 | 5.10 | 1.32 | 66.76 | 1.85 | 1.87 | 1.90 | 1.88 | 2.06 | 2.05 |

### Geometric mean of ratio over the valid rows each language ran

| language | rows | geomean vs C | geomean vs Julia |
|---|---|---|---|
| julia | 8 | 1.00 | 1.00 |
| c | 8 | 1.00 | 1.00 |
| rust | 8 | 0.82 | 0.82 |
| zig | 8 | 0.98 | 0.97 |
| swift | 7 | 1.18 | 1.22 |
| sbcl | 8 | 3.65 | 3.65 |
| javascript | 8 | 3.03 | 3.03 |
| luajit | 8 | 1.34 | 1.33 |
| python | 8 | 11.64 | 11.64 |
| java | 8 | 2.13 | 2.13 |
| haxe | 8 | 6.38 | 6.37 |
| bender-interp | 8 | 3.39 | 3.39 |
| bender-jit | 8 | 3.38 | 3.38 |
| bender-aot | 8 | 3.40 | 3.40 |
| bender-aot-jit | 8 | 3.41 | 3.41 |
| bender-aot-native | 8 | 1.33 | 1.33 |
| bender-aot-native-jit | 8 | 1.35 | 1.35 |

### Eight-row suite: Bender modes (ms, median)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 0.49 | 0.49 | 0.48 | 0.49 | 0.03 | 0.03 |
| parse_integers | 0.07 | 0.07 | 0.07 | 0.07 | 0.07 | 0.08 |
| userfunc_mandelbrot | 0.39 | 0.39 | 0.40 | 0.40 | 0.05 | 0.05 |
| recursion_quicksort | 1.81 | 1.83 | 1.83 | 1.82 | 1.14 | 1.18 |
| iteration_pi_sum | 43.61 | 44.20 | 44.32 | 43.84 | 4.50 | 4.49 |
| matrix_statistics | 2.82 | 2.73 | 2.77 | 2.79 | 2.78 | 2.76 |
| matrix_multiply | 20.84 | 20.68 | 21.02 | 21.15 | 20.86 | 21.09 |
| print_to_file | 10.72 | 10.86 | 11.01 | 10.92 | 11.93 | 11.90 |

### Eight-row suite: Bender modes, ratio to bender-interp (<1 faster)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 1.00 | 1.00 | 0.98 | 1.01 | 0.07 | 0.07 |
| parse_integers | 1.00 | 0.97 | 0.99 | 1.00 | 1.00 | 1.01 |
| userfunc_mandelbrot | 1.00 | 1.01 | 1.01 | 1.01 | 0.12 | 0.12 |
| recursion_quicksort | 1.00 | 1.01 | 1.01 | 1.00 | 0.63 | 0.65 |
| iteration_pi_sum | 1.00 | 1.01 | 1.02 | 1.01 | 0.10 | 0.10 |
| matrix_statistics | 1.00 | 0.97 | 0.98 | 0.99 | 0.99 | 0.98 |
| matrix_multiply | 1.00 | 0.99 | 1.01 | 1.02 | 1.00 | 1.01 |
| print_to_file | 1.00 | 1.01 | 1.03 | 1.02 | 1.11 | 1.11 |
| **geomean** | 1.00 | 1.00 | 1.00 | 1.01 | 0.39 | 0.40 |

### Eight-row suite: Bender modes, ratio to Julia (<1 faster)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 19.78 | 19.82 | 19.41 | 20.06 | 1.30 | 1.34 |
| parse_integers | 1.73 | 1.69 | 1.71 | 1.73 | 1.73 | 1.76 |
| userfunc_mandelbrot | 9.53 | 9.61 | 9.65 | 9.65 | 1.17 | 1.17 |
| recursion_quicksort | 6.98 | 7.07 | 7.05 | 7.01 | 4.40 | 4.55 |
| iteration_pi_sum | 9.80 | 9.93 | 9.96 | 9.85 | 1.01 | 1.01 |
| matrix_statistics | 0.84 | 0.82 | 0.83 | 0.83 | 0.83 | 0.83 |
| matrix_multiply | 0.50 | 0.49 | 0.50 | 0.50 | 0.50 | 0.50 |
| print_to_file | 1.85 | 1.87 | 1.90 | 1.88 | 2.06 | 2.05 |
| **geomean** | 3.39 | 3.38 | 3.40 | 3.41 | 1.33 | 1.35 |


### Peak resident set size (MiB, median over runs; whole process incl. runtime)

| language | peak RSS MiB |
|---|---|
| julia | 361.9 |
| c | 28.8 |
| rust | 29.0 |
| zig | 28.8 |
| swift | 94.5 |
| sbcl | 111.4 |
| javascript | 148.0 |
| luajit | 142.0 |
| python | 82.0 |
| java | 164.6 |
| haxe | 25.0 |
| bender-interp | 97.2 |
| bender-jit | 95.6 |
| bender-aot | 99.7 |
| bender-aot-jit | 98.2 |
| bender-aot-native | 94.7 |
| bender-aot-native-jit | 97.3 |

### Spread: worst per-row max/min across runs

| language | worst max/min | row |
|---|---|---|
| julia | 1.08 | matrix_multiply |
| c | 1.05 | matrix_multiply |
| rust | 1.06 | print_to_file |
| zig | 1.08 | recursion_quicksort |
| swift | 1.07 | matrix_multiply |
| sbcl | 1.08 | recursion_fibonacci |
| javascript | 1.09 | print_to_file |
| luajit | 1.43 | recursion_quicksort |
| python | 1.24 | matrix_multiply |
| java | 1.37 | matrix_multiply |
| haxe | 1.09 | matrix_statistics |
| bender-interp | 1.15 | matrix_statistics |
| bender-jit | 1.12 | matrix_statistics |
| bender-aot | 1.19 | matrix_multiply |
| bender-aot-jit | 1.07 | matrix_statistics |
| bender-aot-native | 1.16 | matrix_multiply |
| bender-aot-native-jit | 1.94 | userfunc_mandelbrot |

### Flagged invalid measurements (median < 0.001 ms: constant-folded or optimised away)

- swift / recursion_fibonacci: 2.50e-05 ms

# Extended multi-language suite

Single thread; wall time of the whole process (includes runtime start-up and, for Julia, JIT compilation); median over blocks; peak RSS from wait4 ru_maxrss. `-` = not run (no implementation, skipped toolchain, build failure or wrong output). Lua = the installed Lua (see versions below). Fortran runs only on request.

### Extended suite: wall time (ms, median of valid samples; bench size)

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 577 | 244 | 323 | 316 | 349 | 437 | 415 | 273 | 575 | 1367 | 1145 | 175 | 4401 | 416 | 1790 | 1848 | 1834 | 1837 | 1852 | 1874 |
| merkletrees | 738 | 334 | 340 | 311 | 575 | 509 | 253 | 328 | 3230 | 3089 | 4278 | 282 | 8699 | 749 | 2022 | 2123 | 2065 | 2028 | 1995 | 2041 |
| nbody | 1062 | 336 | 255 | 210 | 555 | 336 | 476 | 570 | 668 | 12943 | 34166 | 498 | 586 | 1157 | 17865 | 17905 | 17923 | 18107 | 10506 | 10536 |
| spectral-norm | 915 | 296 | 295 | 295 | 304 | 305 | - | 694 | 357 | 12060 | 10500 | 443 | 316 | 1166 | 17443 | 21233 | 17930 | 21623 | 4774 | 4796 |
| fannkuch-redux | 831 | 180 | 153 | 205 | 47.6 | 173 | - | 383 | 294 | 2342 | 4804 | 276 | 3282 | 558 | 3362 | 3338 | 3361 | 3380 | 1875 | 1887 |
| nsieve | 803 | 292 | 300 | 281 | 293 | 281 | 936 | 525 | 1087 | 2398 | 10170 | 438 | 303 | 581 | 3483 | 3493 | 3493 | 3501 | 2672 | 2648 |
| lru | 1144 | 342 | 549 | 194 | - | 724 | 1100 | 4850 | 8907 | 5488 | 6915 | 593 | 1225 | 990 | 13491 | 13458 | 13168 | 13480 | 12942 | 13458 |
| coro-prime-sieve | 32215 | 14.7 | 224 | 14.6 | 136 | 27.2 | 50.0 | 336 | 62.7 | 123 | 321 | 707 | 25.5 | 26.8 | 229 | 229 | 223 | 219 | 222 | 231 |
| json-serde | 1074 | 215 | 112 | 210 | 106 | 843 | 330 | 196 | 507 | 726 | 288 | 652 | - | - | 1007 | 1001 | 1010 | 1012 | 909 | 912 |
| sha256 | 842 | 205 | 214 | 186 | 204 | 209 | 425 | 461 | 283 | 8520 | 92595 | 337 | 1324 | 565 | 39437 | 39613 | 40600 | 40869 | 18552 | 18723 |
| opensimplex | 1043 | 233 | 221 | 214 | 199 | 208 | 456 | 526 | 301 | 8820 | 23694 | 376 | 251 | 360 | 8684 | 8815 | 8870 | 8961 | 1906 | 1903 |

### Extended suite: peak RSS (MiB, median; whole process incl. runtime)

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 241.8 | 5.4 | 9.6 | 9.7 | 18.7 | 13.7 | 122.1 | 197.5 | 64.8 | 49.2 | 22.0 | 149.1 | 10.1 | 15.7 | 438.0 | 437.2 | 437.8 | 437.5 | 438.6 | 437.0 |
| merkletrees | 244.0 | 13.5 | 13.6 | 17.8 | 27.8 | 21.7 | 136.6 | 131.6 | 85.5 | 73.4 | 82.8 | 162.2 | 26.1 | 29.7 | 690.9 | 521.4 | 512.9 | 593.0 | 723.2 | 598.7 |
| nbody | 252.2 | 1.4 | 1.5 | 1.6 | 3.7 | 5.7 | 40.5 | 45.3 | 1.9 | 1.7 | 14.5 | 47.2 | 2.2 | 4.1 | 6.1 | 6.1 | 5.3 | 5.4 | 5.7 | 5.7 |
| spectral-norm | 235.2 | 1.5 | 1.6 | 1.7 | 4.2 | 5.7 | - | 44.9 | 2.0 | 1.9 | 23.7 | 47.3 | 2.6 | 4.3 | 6.0 | 6.0 | 5.6 | 5.6 | 5.7 | 5.6 |
| fannkuch-redux | 224.0 | 1.4 | 1.5 | 1.6 | 4.1 | 1.8 | - | 42.8 | 2.0 | 1.7 | 14.1 | 43.9 | 2.5 | 4.2 | 5.9 | 6.0 | 5.5 | 5.7 | 5.5 | 5.6 |
| nsieve | 220.0 | 69.8 | 69.9 | 70.1 | 72.5 | 54.6 | 589.2 | 111.5 | 703.0 | 954.6 | 479.0 | 116.4 | 60.8 | 43.0 | 74.5 | 74.2 | 73.7 | 74.0 | 74.0 | 73.9 |
| lru | 246.5 | 1.4 | 1.7 | 3.3 | - | 5.8 | 365.5 | 72.0 | 3.2 | 2.8 | 15.0 | 276.8 | 2.5 | 4.2 | 7.9 | 7.8 | 7.3 | 7.4 | 7.5 | 7.3 |
| coro-prime-sieve | 227.3 | 1.5 | 3.8 | 1.7 | 8.0 | 5.8 | 40.4 | 62.7 | 3.2 | 3.8 | 26.1 | 115.8 | 2.4 | 4.1 | 31.4 | 31.4 | 31.2 | 30.9 | 31.0 | 31.0 |
| json-serde | 335.2 | 53.1 | 135.2 | 61.2 | 31.3 | 54.1 | 114.0 | 94.2 | 62.2 | 56.5 | 68.9 | 315.0 | - | - | 94.5 | 95.8 | 96.0 | 96.1 | 96.1 | 96.3 |
| sha256 | 256.9 | 4.0 | 4.2 | 4.5 | 9.8 | 9.0 | 50.6 | 104.4 | 13.0 | 20.6 | 22.6 | 53.4 | 12.4 | 14.7 | 30.8 | 30.8 | 30.7 | 31.1 | 30.8 | 31.2 |
| opensimplex | 229.1 | 1.4 | 1.5 | 1.7 | 3.7 | 5.6 | 94.8 | 46.2 | 2.1 | 1.7 | 14.2 | 47.0 | 2.5 | 4.3 | 7.5 | 7.0 | 7.1 | 7.5 | 6.8 | 8.1 |

### Extended suite: time ratio to c (<1 faster; geomean over the benchmarks both ran)

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 2.36 | 1.00 | 1.32 | 1.29 | 1.43 | 1.79 | 1.70 | 1.12 | 2.35 | 5.59 | 4.69 | 0.72 | 18.00 | 1.70 | 7.32 | 7.56 | 7.50 | 7.51 | 7.58 | 7.67 |
| merkletrees | 2.21 | 1.00 | 1.02 | 0.93 | 1.73 | 1.53 | 0.76 | 0.98 | 9.68 | 9.26 | 12.83 | 0.84 | 26.08 | 2.25 | 6.06 | 6.36 | 6.19 | 6.08 | 5.98 | 6.12 |
| nbody | 3.16 | 1.00 | 0.76 | 0.62 | 1.65 | 1.00 | 1.41 | 1.70 | 1.99 | 38.51 | 101.65 | 1.48 | 1.74 | 3.44 | 53.15 | 53.27 | 53.33 | 53.87 | 31.26 | 31.35 |
| spectral-norm | 3.09 | 1.00 | 0.99 | 1.00 | 1.02 | 1.03 | - | 2.34 | 1.20 | 40.70 | 35.43 | 1.49 | 1.07 | 3.93 | 58.87 | 71.66 | 60.51 | 72.97 | 16.11 | 16.19 |
| fannkuch-redux | 4.60 | 1.00 | 0.85 | 1.14 | 0.26 | 0.96 | - | 2.12 | 1.63 | 12.98 | 26.63 | 1.53 | 18.20 | 3.09 | 18.64 | 18.50 | 18.63 | 18.74 | 10.39 | 10.46 |
| nsieve | 2.75 | 1.00 | 1.03 | 0.96 | 1.00 | 0.96 | 3.20 | 1.80 | 3.72 | 8.21 | 34.80 | 1.50 | 1.04 | 1.99 | 11.92 | 11.95 | 11.95 | 11.98 | 9.14 | 9.06 |
| lru | 3.35 | 1.00 | 1.61 | 0.57 | - | 2.12 | 3.22 | 14.19 | 26.07 | 16.06 | 20.24 | 1.74 | 3.59 | 2.90 | 39.49 | 39.39 | 38.54 | 39.45 | 37.88 | 39.39 |
| coro-prime-sieve | 2196.31 | 1.00 | 15.27 | 0.99 | 9.26 | 1.85 | 3.41 | 22.93 | 4.27 | 8.38 | 21.86 | 48.17 | 1.74 | 1.82 | 15.60 | 15.59 | 15.23 | 14.91 | 15.15 | 15.73 |
| json-serde | 5.00 | 1.00 | 0.52 | 0.98 | 0.49 | 3.92 | 1.54 | 0.91 | 2.36 | 3.38 | 1.34 | 3.03 | - | - | 4.69 | 4.66 | 4.70 | 4.71 | 4.23 | 4.24 |
| sha256 | 4.10 | 1.00 | 1.04 | 0.90 | 0.99 | 1.02 | 2.07 | 2.24 | 1.38 | 41.47 | 450.68 | 1.64 | 6.45 | 2.75 | 191.95 | 192.81 | 197.61 | 198.92 | 90.30 | 91.13 |
| opensimplex | 4.47 | 1.00 | 0.94 | 0.92 | 0.85 | 0.89 | 1.95 | 2.25 | 1.29 | 37.78 | 101.47 | 1.61 | 1.08 | 1.54 | 37.19 | 37.75 | 37.99 | 38.38 | 8.16 | 8.15 |
| **geomean** | 6.10 | 1.00 | 1.24 | 0.91 | 1.16 | 1.39 | 1.94 | 2.51 | 2.96 | 14.54 | 26.94 | 2.00 | 3.85 | 2.43 | 22.17 | 22.75 | 22.34 | 22.77 | 13.95 | 14.11 |

### Extended suite: time ratio to julia (<1 faster; geomean over the benchmarks both ran)

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 1.00 | 0.42 | 0.56 | 0.55 | 0.61 | 0.76 | 0.72 | 0.47 | 1.00 | 2.37 | 1.98 | 0.30 | 7.62 | 0.72 | 3.10 | 3.20 | 3.18 | 3.18 | 3.21 | 3.25 |
| merkletrees | 1.00 | 0.45 | 0.46 | 0.42 | 0.78 | 0.69 | 0.34 | 0.44 | 4.37 | 4.18 | 5.79 | 0.38 | 11.78 | 1.01 | 2.74 | 2.88 | 2.80 | 2.75 | 2.70 | 2.76 |
| nbody | 1.00 | 0.32 | 0.24 | 0.20 | 0.52 | 0.32 | 0.45 | 0.54 | 0.63 | 12.18 | 32.16 | 0.47 | 0.55 | 1.09 | 16.82 | 16.86 | 16.87 | 17.05 | 9.89 | 9.92 |
| spectral-norm | 1.00 | 0.32 | 0.32 | 0.32 | 0.33 | 0.33 | - | 0.76 | 0.39 | 13.18 | 11.48 | 0.48 | 0.35 | 1.27 | 19.07 | 23.21 | 19.60 | 23.63 | 5.22 | 5.24 |
| fannkuch-redux | 1.00 | 0.22 | 0.18 | 0.25 | 0.06 | 0.21 | - | 0.46 | 0.35 | 2.82 | 5.78 | 0.33 | 3.95 | 0.67 | 4.05 | 4.02 | 4.05 | 4.07 | 2.26 | 2.27 |
| nsieve | 1.00 | 0.36 | 0.37 | 0.35 | 0.36 | 0.35 | 1.17 | 0.65 | 1.35 | 2.99 | 12.67 | 0.55 | 0.38 | 0.72 | 4.34 | 4.35 | 4.35 | 4.36 | 3.33 | 3.30 |
| lru | 1.00 | 0.30 | 0.48 | 0.17 | - | 0.63 | 0.96 | 4.24 | 7.78 | 4.80 | 6.04 | 0.52 | 1.07 | 0.87 | 11.79 | 11.76 | 11.51 | 11.78 | 11.31 | 11.76 |
| coro-prime-sieve | 1.00 | 0.00 | 0.01 | 0.00 | 0.00 | 0.00 | 0.00 | 0.01 | 0.00 | 0.00 | 0.01 | 0.02 | 0.00 | 0.00 | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 |
| json-serde | 1.00 | 0.20 | 0.10 | 0.20 | 0.10 | 0.78 | 0.31 | 0.18 | 0.47 | 0.68 | 0.27 | 0.61 | - | - | 0.94 | 0.93 | 0.94 | 0.94 | 0.85 | 0.85 |
| sha256 | 1.00 | 0.24 | 0.25 | 0.22 | 0.24 | 0.25 | 0.50 | 0.55 | 0.34 | 10.11 | 109.91 | 0.40 | 1.57 | 0.67 | 46.81 | 47.02 | 48.19 | 48.51 | 22.02 | 22.22 |
| opensimplex | 1.00 | 0.22 | 0.21 | 0.20 | 0.19 | 0.20 | 0.44 | 0.50 | 0.29 | 8.46 | 22.72 | 0.36 | 0.24 | 0.35 | 8.33 | 8.45 | 8.51 | 8.59 | 1.83 | 1.82 |
| **geomean** | 1.00 | 0.16 | 0.20 | 0.15 | 0.18 | 0.23 | 0.29 | 0.41 | 0.49 | 2.38 | 4.42 | 0.33 | 0.62 | 0.39 | 3.63 | 3.73 | 3.66 | 3.73 | 2.29 | 2.31 |

### Extended suite: peak RSS ratio to c

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 44.60 | 1.00 | 1.76 | 1.78 | 3.45 | 2.52 | 22.52 | 36.43 | 11.95 | 9.08 | 4.06 | 27.49 | 1.86 | 2.89 | 80.79 | 80.63 | 80.74 | 80.69 | 80.90 | 80.60 |
| merkletrees | 18.13 | 1.00 | 1.01 | 1.32 | 2.06 | 1.61 | 10.16 | 9.78 | 6.35 | 5.46 | 6.15 | 12.06 | 1.94 | 2.21 | 51.36 | 38.76 | 38.12 | 44.08 | 53.75 | 44.50 |
| nbody | 183.45 | 1.00 | 1.08 | 1.19 | 2.69 | 4.11 | 29.44 | 32.95 | 1.41 | 1.26 | 10.51 | 34.30 | 1.61 | 3.00 | 4.41 | 4.43 | 3.88 | 3.91 | 4.17 | 4.11 |
| spectral-norm | 161.88 | 1.00 | 1.08 | 1.19 | 2.90 | 3.94 | - | 30.87 | 1.34 | 1.33 | 16.31 | 32.58 | 1.80 | 2.97 | 4.11 | 4.16 | 3.87 | 3.85 | 3.91 | 3.87 |
| fannkuch-redux | 164.77 | 1.00 | 1.07 | 1.21 | 3.02 | 1.34 | - | 31.49 | 1.44 | 1.23 | 10.34 | 32.31 | 1.80 | 3.13 | 4.36 | 4.38 | 4.06 | 4.17 | 4.02 | 4.09 |
| nsieve | 3.15 | 1.00 | 1.00 | 1.00 | 1.04 | 0.78 | 8.44 | 1.60 | 10.07 | 13.68 | 6.86 | 1.67 | 0.87 | 0.62 | 1.07 | 1.06 | 1.06 | 1.06 | 1.06 | 1.06 |
| lru | 173.40 | 1.00 | 1.20 | 2.33 | - | 4.11 | 257.04 | 50.66 | 2.24 | 1.98 | 10.58 | 194.68 | 1.77 | 2.99 | 5.54 | 5.47 | 5.14 | 5.20 | 5.30 | 5.16 |
| coro-prime-sieve | 156.42 | 1.00 | 2.59 | 1.15 | 5.48 | 4.01 | 27.78 | 43.13 | 2.18 | 2.60 | 17.99 | 79.71 | 1.67 | 2.85 | 21.61 | 21.61 | 21.46 | 21.25 | 21.35 | 21.32 |
| json-serde | 6.32 | 1.00 | 2.55 | 1.15 | 0.59 | 1.02 | 2.15 | 1.78 | 1.17 | 1.06 | 1.30 | 5.94 | - | - | 1.78 | 1.81 | 1.81 | 1.81 | 1.81 | 1.81 |
| sha256 | 63.97 | 1.00 | 1.05 | 1.11 | 2.43 | 2.24 | 12.60 | 26.00 | 3.23 | 5.12 | 5.63 | 13.31 | 3.08 | 3.65 | 7.67 | 7.67 | 7.65 | 7.74 | 7.66 | 7.77 |
| opensimplex | 164.72 | 1.00 | 1.06 | 1.19 | 2.63 | 4.04 | 68.17 | 33.21 | 1.54 | 1.25 | 10.22 | 33.78 | 1.79 | 3.12 | 5.37 | 5.06 | 5.10 | 5.40 | 4.88 | 5.85 |
| **geomean** | 57.45 | 1.00 | 1.31 | 1.29 | 2.27 | 2.32 | 20.86 | 17.92 | 2.72 | 2.67 | 7.52 | 22.70 | 1.75 | 2.53 | 7.28 | 7.08 | 6.84 | 7.00 | 7.10 | 7.08 |

### Extended suite: peak RSS ratio to julia

| benchmark | julia | c | rust | zig | go | swift | sbcl | javascript | luajit | lua | python | java | haxe | haxe-jit | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 1.00 | 0.02 | 0.04 | 0.04 | 0.08 | 0.06 | 0.50 | 0.82 | 0.27 | 0.20 | 0.09 | 0.62 | 0.04 | 0.06 | 1.81 | 1.81 | 1.81 | 1.81 | 1.81 | 1.81 |
| merkletrees | 1.00 | 0.06 | 0.06 | 0.07 | 0.11 | 0.09 | 0.56 | 0.54 | 0.35 | 0.30 | 0.34 | 0.66 | 0.11 | 0.12 | 2.83 | 2.14 | 2.10 | 2.43 | 2.96 | 2.45 |
| nbody | 1.00 | 0.01 | 0.01 | 0.01 | 0.01 | 0.02 | 0.16 | 0.18 | 0.01 | 0.01 | 0.06 | 0.19 | 0.01 | 0.02 | 0.02 | 0.02 | 0.02 | 0.02 | 0.02 | 0.02 |
| spectral-norm | 1.00 | 0.01 | 0.01 | 0.01 | 0.02 | 0.02 | - | 0.19 | 0.01 | 0.01 | 0.10 | 0.20 | 0.01 | 0.02 | 0.03 | 0.03 | 0.02 | 0.02 | 0.02 | 0.02 |
| fannkuch-redux | 1.00 | 0.01 | 0.01 | 0.01 | 0.02 | 0.01 | - | 0.19 | 0.01 | 0.01 | 0.06 | 0.20 | 0.01 | 0.02 | 0.03 | 0.03 | 0.02 | 0.03 | 0.02 | 0.02 |
| nsieve | 1.00 | 0.32 | 0.32 | 0.32 | 0.33 | 0.25 | 2.68 | 0.51 | 3.20 | 4.34 | 2.18 | 0.53 | 0.28 | 0.20 | 0.34 | 0.34 | 0.34 | 0.34 | 0.34 | 0.34 |
| lru | 1.00 | 0.01 | 0.01 | 0.01 | - | 0.02 | 1.48 | 0.29 | 0.01 | 0.01 | 0.06 | 1.12 | 0.01 | 0.02 | 0.03 | 0.03 | 0.03 | 0.03 | 0.03 | 0.03 |
| coro-prime-sieve | 1.00 | 0.01 | 0.02 | 0.01 | 0.04 | 0.03 | 0.18 | 0.28 | 0.01 | 0.02 | 0.12 | 0.51 | 0.01 | 0.02 | 0.14 | 0.14 | 0.14 | 0.14 | 0.14 | 0.14 |
| json-serde | 1.00 | 0.16 | 0.40 | 0.18 | 0.09 | 0.16 | 0.34 | 0.28 | 0.19 | 0.17 | 0.21 | 0.94 | - | - | 0.28 | 0.29 | 0.29 | 0.29 | 0.29 | 0.29 |
| sha256 | 1.00 | 0.02 | 0.02 | 0.02 | 0.04 | 0.04 | 0.20 | 0.41 | 0.05 | 0.08 | 0.09 | 0.21 | 0.05 | 0.06 | 0.12 | 0.12 | 0.12 | 0.12 | 0.12 | 0.12 |
| opensimplex | 1.00 | 0.01 | 0.01 | 0.01 | 0.02 | 0.02 | 0.41 | 0.20 | 0.01 | 0.01 | 0.06 | 0.21 | 0.01 | 0.02 | 0.03 | 0.03 | 0.03 | 0.03 | 0.03 | 0.04 |
| **geomean** | 1.00 | 0.02 | 0.02 | 0.02 | 0.04 | 0.04 | 0.46 | 0.31 | 0.05 | 0.05 | 0.13 | 0.40 | 0.02 | 0.04 | 0.13 | 0.12 | 0.12 | 0.12 | 0.12 | 0.12 |

### Extended suite: Bender modes (ms, median)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees | 1789.9 | 1847.7 | 1834.1 | 1836.5 | 1852.3 | 1873.9 |
| merkletrees | 2022.0 | 2123.1 | 2065.1 | 2028.2 | 1994.5 | 2040.7 |
| nbody | 17864.7 | 17905.3 | 17923.2 | 18107.1 | 10506.1 | 10536.2 |
| spectral-norm | 17443.1 | 21233.1 | 17929.9 | 21622.9 | 4774.5 | 4796.0 |
| fannkuch-redux | 3362.1 | 3337.6 | 3361.3 | 3379.7 | 1874.8 | 1887.1 |
| nsieve | 3482.6 | 3493.3 | 3493.0 | 3501.0 | 2671.5 | 2648.4 |
| lru | 13490.7 | 13457.6 | 13168.2 | 13479.7 | 12942.3 | 13458.4 |
| coro-prime-sieve | 228.8 | 228.6 | 223.4 | 218.6 | 222.2 | 230.7 |
| json-serde | 1007.1 | 1001.3 | 1009.6 | 1011.9 | 909.0 | 911.7 |
| sha256 | 39437.1 | 39613.2 | 40600.5 | 40868.7 | 18552.4 | 18722.5 |
| opensimplex | 8683.8 | 8814.8 | 8869.9 | 8961.5 | 1905.9 | 1902.8 |

### Extended suite: Bender modes, ratio to bender-interp (<1 faster)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees | 1.00 | 1.03 | 1.02 | 1.03 | 1.03 | 1.05 |
| merkletrees | 1.00 | 1.05 | 1.02 | 1.00 | 0.99 | 1.01 |
| nbody | 1.00 | 1.00 | 1.00 | 1.01 | 0.59 | 0.59 |
| spectral-norm | 1.00 | 1.22 | 1.03 | 1.24 | 0.27 | 0.27 |
| fannkuch-redux | 1.00 | 0.99 | 1.00 | 1.01 | 0.56 | 0.56 |
| nsieve | 1.00 | 1.00 | 1.00 | 1.01 | 0.77 | 0.76 |
| lru | 1.00 | 1.00 | 0.98 | 1.00 | 0.96 | 1.00 |
| coro-prime-sieve | 1.00 | 1.00 | 0.98 | 0.96 | 0.97 | 1.01 |
| json-serde | 1.00 | 0.99 | 1.00 | 1.00 | 0.90 | 0.91 |
| sha256 | 1.00 | 1.00 | 1.03 | 1.04 | 0.47 | 0.47 |
| opensimplex | 1.00 | 1.02 | 1.02 | 1.03 | 0.22 | 0.22 |
| **geomean** | 1.00 | 1.03 | 1.01 | 1.03 | 0.63 | 0.64 |

### Extended suite: Bender modes, ratio to Julia (<1 faster)

| row | bender-interp | bender-jit | bender-aot | bender-aot-jit | bender-aot-native | bender-aot-native-jit |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees | 3.10 | 3.20 | 3.18 | 3.18 | 3.21 | 3.25 |
| merkletrees | 2.74 | 2.88 | 2.80 | 2.75 | 2.70 | 2.76 |
| nbody | 16.82 | 16.86 | 16.87 | 17.05 | 9.89 | 9.92 |
| spectral-norm | 19.07 | 23.21 | 19.60 | 23.63 | 5.22 | 5.24 |
| fannkuch-redux | 4.05 | 4.02 | 4.05 | 4.07 | 2.26 | 2.27 |
| nsieve | 4.34 | 4.35 | 4.35 | 4.36 | 3.33 | 3.30 |
| lru | 11.79 | 11.76 | 11.51 | 11.78 | 11.31 | 11.76 |
| coro-prime-sieve | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 |
| json-serde | 0.94 | 0.93 | 0.94 | 0.94 | 0.85 | 0.85 |
| sha256 | 46.81 | 47.02 | 48.19 | 48.51 | 22.02 | 22.22 |
| opensimplex | 8.33 | 8.45 | 8.51 | 8.59 | 1.83 | 1.82 |
| **geomean** | 3.63 | 3.73 | 3.66 | 3.73 | 2.29 | 2.31 |

### Extended suite: status

- lru/go: build failed: 1.go:8:2: no required module provides package github.com/elliotchance/orderedmap: go.mod file not found in current directory or any parent directory; see 'go help modules' 
- json-serde/haxe_hlc: disabled: vendored program fails at the expected md5 on HL: HashLink's Float->String emits at most 15 significant digits (e.g. -65.613617 where the reference needs the 17-digit shortest round-trip -65.61361699999998), so haxe.Json.stringify cannot match; Haxe has no printf and a correctly rounded shortest-float printer was out of scope
- json-serde/haxe_hl: disabled: vendored program fails at the expected md5 on HL: HashLink's Float->String emits at most 15 significant digits (e.g. -65.613617 where the reference needs the 17-digit shortest round-trip -65.61361699999998), so haxe.Json.stringify cannot match; Haxe has no printf and a correctly rounded shortest-float printer was out of scope
- not run (multi-threaded upstream, use --include-mt): spectral-norm/sbcl, fannkuch-redux/sbcl

### Extended suite: toolchains

- julia: julia version 1.13.4
- c: Apple clang version 21.0.0 (clang-2100.4.1.1)
- rust: rustc 1.100.1 (20ddd0171 2026-11-25) (Homebrew)
- zig: 0.17.1
- go: go version go1.27.4 darwin/arm64
- swift: Apple Swift version 6.4.2 (swiftlang-6.4.2.1.9 clang-2100.4.1.1)
- sbcl: SBCL 2.6.11
- javascript: v26.14.0
- luajit: LuaJIT 2.1.1795877850 -- Copyright (C) 2005-2026 Mike Pall. https://luajit.org/
- lua: Lua 5.5.1  Copyright (C) 1994-2026 Lua.org, PUC-Rio
- python: Python 3.14.2
- java: openjdk version "27.0.1.1" 2026-11-17
- haxe: 4.3.7
- haxe-jit: 4.3.7
- bender-interp: bender (repo build) d7f733e77 [bender-interp]
- bender-jit: bender (repo build) d7f733e77 [bender-jit]
- bender-aot: bender (repo build) d7f733e77 [bender-aot]
- bender-aot-jit: bender (repo build) d7f733e77 [bender-aot-jit]
- bender-aot-native: bender (repo build) d7f733e77 [bender-aot-native]
- bender-aot-native-jit: bender (repo build) d7f733e77 [bender-aot-native-jit]


## Build status

- julia: built
- c: built
- rust: built
- zig: built
- go: build failed: /opt/homebrew/bin/go failed (rc=1): rf.go:29:2: no required module provides package gonum.org/v1/gonum/mat: go.mod file not found in current directory or any parent directory; see 'go help modules'
perf.go:30:2: no required module provides package gonum.org/v1/gonum/stat: go.mod file not found in current directory or any parent directory; see 'go help modules'
perf.go:31:2: no required module provides package gonum.org/v1/netlib/blas/netlib: go.mod file not found in current directory or any parent directory; see 'go help modules'

- swift: built
- sbcl: built
- javascript: built
- luajit: built
- lua: extended suite only (see its status section)
- python: built
- java: built
- haxe: built
- bender-interp: built
- bender-jit: built
- bender-aot: built
- bender-aot-jit: built
- bender-aot-native: built
- bender-aot-native-jit: built

## Versions

- julia: julia version 1.13.4
- c: Apple clang version 21.0.0 (clang-2100.4.1.1)
- rust: rustc 1.100.1 (20ddd0171 2026-11-25) (Homebrew)
- zig: 0.17.1
- swift: Apple Swift version 6.4.2 (swiftlang-6.4.2.1.9 clang-2100.4.1.1)
- sbcl: SBCL 2.6.11
- javascript: v26.14.0
- luajit: LuaJIT 2.1.1795877850 -- Copyright (C) 2005-2026 Mike Pall. https://luajit.org/
- python: Python 3.14.2
- java: openjdk version "27.0.1.1" 2026-11-17
- haxe: 4.3.7
- bender-interp: bender (repo build) d7f733e77 [bender-interp]
- bender-jit: bender (repo build) d7f733e77 [bender-jit]
- bender-aot: bender (repo build) d7f733e77 [bender-aot]
- bender-aot-jit: bender (repo build) d7f733e77 [bender-aot-jit]
- bender-aot-native: bender (repo build) d7f733e77 [bender-aot-native]
- bender-aot-native-jit: bender (repo build) d7f733e77 [bender-aot-native-jit]
