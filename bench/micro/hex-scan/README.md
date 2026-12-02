# Short explicit base-16 integers

AI-authored reader optimization and AOT experiment. For an explicit base
of 16, 1–13 plain ASCII hexadecimal digits fit exactly in binary64. Accumulate
them in a machine integer and convert once. Every other spelling still takes
the original reader, including sign, separator, radix point, exponent, and
long inputs where rounding matters. The `scan-number` call and its poll,
original random draws, hexadecimal text creation, and every round-trip
assertion remain in the benchmark. No new flags or ABI.

On Apple M2 Pro, the **entire vendored 1,000-value workload**, measured in
batches of 64 invocations, took **0.2015 ms before, 0.1725 ms after**. The
new runtime was faster in 10/10 alternating pairs (paired geometric time
ratio 0.854). This was a linked-archive comparison: the executable changes,
but both links used exactly the same generated image C and native executor C.
Offline emit and both links together took 3.08 s, excluded from timings. In
the separate full-suite four-arm panel the parse kernel fell from 0.186 to
0.150 ms with the matrix port held fixed.

The old and new shared libraries agreed on status **and output bits** for
37,192 cases, including mixed case, every possible byte in the middle of a
token, leading zeroes, rounding boundaries, signs, exponents, malformed
and non-hex bases. `make test NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1` passed
in the implementation worktree (including the expanded parse suite).

[Paired samples, commands, hashes and expected output](results.json).
To repeat on this host with separately built archives, use
`python3 -I bench/micro/hex-scan/screen.py NEW_OUTPUT WORKSPACE OLD_A NEW_A SUITE_SOURCE --old-dylib OLD_DYLIB`.
Build both runtime archives with native executors and root-turn reuse;
`NEW_A` is next to its corresponding `libbender.dylib`.
