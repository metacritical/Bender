# Benchmarks Game performance-size oracles

**AI-authored report and oracle generation.** Measurements are rough single wall-clock runs, including process startup and output writing, on this machine; other concurrent work was active. They are not performance claims. Bender ran in source mode. Each SBCL port was compiled with `compile-file` in a fresh SBCL 2.6.10 process, then loaded in a separate non-interactive process and called as `cl-user::game-main`, matching the tuple harness. Locale was C and Bender/SBCL/DYLD environment overrides were cleared. Bytes were compared with exact binary equality, not numeric tolerance.

## Existing correctness gates

`make -j4` passed. `test-benchmarksgame.sh` passed 19/19 checks (generated input and source and plain AOT image for each of the nine programs). It requires the explicit Bender binary argument; the requested bare invocation cannot run. At the time of testing, `compare-tuples.py --help` raised `IndexError` because the script requires a positional root before dispatch and does not implement help. An isolated `/private/tmp` root with a checkout symlink was used to run its `build`, `sbcl-build`, and `check` commands. Its check validated source, native off, native default, and SBCL for every program at small and harness performance sizes. Its spectralnorm performance size is 2000 rather than the 5500 below.

All nine independently compiled SBCL small outputs exactly matched their respective existing `expected/*.out`: fasta, binary-trees, mandelbrot, revcomp, k-nucleotide, regex-redux, nbody, spectralnorm, and fannkuch each **PASS**. No float formatting difference (`~,9f` versus `%.9f`) or other divergence was observed at either tested size.

## Performance-size outputs

For the three stdin programs N denotes the size passed to Bender fasta to generate their common input, not a command-line argument to the reader. That 4,066,745-byte input is `expected/input.400000.fa`, SHA-256 `e625b0d3c6a3a83de6a9ba2b38c31010494539375c09096359e4286f56beaee0`. Nbody uses 5,000,000 instead of CLBG 50,000,000 and fannkuch uses 10 instead of CLBG 12, because the latter sizes are too slow for this gate.

| Program | N | Output bytes | SHA-256 | Bender == SBCL | Bender wall s | SBCL wall s |
|---|---:|---:|---|---|---:|---:|
| fasta | 700000 | 7116745 | `7888a5bae9834cf87ae04c7efe7fff91b2f36c5fc5f5b91008a7ebfe8dfe2cc0` | yes | 1.451 | 0.191 |
| binary-trees | 16 | 357 | `3b9e63e2b3523d282d08c35b889a2343c0ee7a24a2540ce6a41bc58f782cd7ff` | yes | 2.180 | 0.124 |
| mandelbrot | 1600 | 320013 | `b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1` | yes | 2.021 | 0.225 |
| revcomp | 400000 | 4066745 | `a1624ee42c880bb1dcb0990a5e16b16ff69abb9188a39b1174a56dd9a234c059` | yes | 0.332 | 0.345 |
| k-nucleotide | 400000 | 251 | `501e3f19cc633e53c03542d39b5bad2d23305f74a9852851975e99d3f12363a8` | yes | 2.393 | 1.093 |
| regex-redux | 400000 | 285 | `282df529b959a50163caa268dcf60689fe0c74b9b7e50a1b0afe58332c9781ed` | yes | 1.199 | 1.869 |
| nbody | 5000000 | 26 | `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8` | yes | 12.629 | 9.588 |
| spectralnorm | 5500 | 12 | `f9d5b5e3eb7657cf1bbba4cc856651864df9cd9fd9a6be9b9bc5fcbb67150deb` | yes | 76.656 | 7.529 |
| fannkuch | 10 | 27 | `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8` | yes | 3.780 | 0.229 |

Outputs larger than 1,000,000 bytes are represented by SHA-256 only; smaller outputs are stored byte-for-byte. Run `bash bench/benchmarksgame/freeze-expected.sh --verify` after building Bender; it freshly compiles each SBCL port, checks both output streams for equality, and checks frozen bytes or hashes. Without `--verify` it regenerates fixtures. Temporary outputs are kept in the printed temporary directory for inspection.
