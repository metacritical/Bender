# Cross-language port verification (AI-authored)

AI-authored ports and verification report; timings are approximate one-run wall seconds, not performance measurements. Concurrent verification may affect timings. Seven spectralnorm runtimes were inadvertently checked twice; the table reports the concurrent run, while Python was run once. PASS means byte-identical to the checked-in oracle (or matching SHA-256 for the two large outputs). Each run has a 600-second timeout.

Existing perf sizes: binary-trees 16; fannkuch 10; mandelbrot 1600; nbody 5000000; spectralnorm 5500. Results use `bench/benchmarksgame/expected/perf/`.

| Runtime | Program | Result | Invocation (repository root) |
|---|---|---|---|
| Python 3.14.10 | binary-trees | PASS 1.68s | `/opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/binary-trees.py 16` |
| Python 3.14.10 | fannkuch | PASS 4.09s | `/opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/fannkuch.py 10` |
| Python 3.14.10 | mandelbrot | PASS 6.28s | `/opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/mandelbrot.py 1600` |
| Python 3.14.10 | nbody | PASS 19.60s | `/opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/nbody.py 5000000` |
| Python 3.14.10 | spectralnorm | PASS 144.05s | `/opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/spectralnorm.py 5500` |
| Chez 10.4.1 | binary-trees | PASS 0.22s | `chez --script bench/benchmarksgame/ports/chez/binary-trees.ss 16` |
| Chez 10.4.1 | fannkuch | PASS 0.49s | `chez --script bench/benchmarksgame/ports/chez/fannkuch.ss 10` |
| Chez 10.4.1 | mandelbrot | PASS 0.29s | `chez --script bench/benchmarksgame/ports/chez/mandelbrot.ss 1600` |
| Chez 10.4.1 | nbody | PASS 2.15s | `chez --script bench/benchmarksgame/ports/chez/nbody.ss 5000000` |
| Chez 10.4.1 | spectralnorm | PASS 7.57s | `chez --script bench/benchmarksgame/ports/chez/spectralnorm.ss 5500` |
| Node v26.13.0 | binary-trees | PASS 0.38s | `node bench/benchmarksgame/ports/js/binary-trees.js 16` |
| Node v26.13.0 | fannkuch | PASS 0.26s | `node bench/benchmarksgame/ports/js/fannkuch.js 10` |
| Node v26.13.0 | mandelbrot | PASS 0.36s | `node bench/benchmarksgame/ports/js/mandelbrot.js 1600` |
| Node v26.13.0 | nbody | PASS 0.37s | `node bench/benchmarksgame/ports/js/nbody.js 5000000` |
| Node v26.13.0 | spectralnorm | PASS 2.26s | `node bench/benchmarksgame/ports/js/spectralnorm.js 5500` |
| Bun 1.4.3 | binary-trees | PASS 0.29s | `bun bench/benchmarksgame/ports/js/binary-trees.js 16` |
| Bun 1.4.3 | fannkuch | PASS 0.18s | `bun bench/benchmarksgame/ports/js/fannkuch.js 10` |
| Bun 1.4.3 | mandelbrot | PASS 0.23s | `bun bench/benchmarksgame/ports/js/mandelbrot.js 1600` |
| Bun 1.4.3 | nbody | PASS 0.34s | `bun bench/benchmarksgame/ports/js/nbody.js 5000000` |
| Bun 1.4.3 | spectralnorm | PASS 2.16s | `bun bench/benchmarksgame/ports/js/spectralnorm.js 5500` |
| Deno 2.9.8 | binary-trees | PASS 0.32s | `deno run bench/benchmarksgame/ports/js/binary-trees.js 16` |
| Deno 2.9.8 | fannkuch | PASS 0.22s | `deno run bench/benchmarksgame/ports/js/fannkuch.js 10` |
| Deno 2.9.8 | mandelbrot | PASS 0.33s | `deno run bench/benchmarksgame/ports/js/mandelbrot.js 1600` |
| Deno 2.9.8 | nbody | PASS 0.33s | `deno run bench/benchmarksgame/ports/js/nbody.js 5000000` |
| Deno 2.9.8 | spectralnorm | PASS 2.48s | `deno run bench/benchmarksgame/ports/js/spectralnorm.js 5500` |
| Lua 5.5.1 | binary-trees | PASS 2.04s | `lua bench/benchmarksgame/ports/lua/binary-trees.lua 16` |
| Lua 5.5.1 | fannkuch | PASS 2.64s | `lua bench/benchmarksgame/ports/lua/fannkuch.lua 10` |
| Lua 5.5.1 | mandelbrot | PASS 2.45s | `lua bench/benchmarksgame/ports/lua/mandelbrot.lua 1600` |
| Lua 5.5.1 | nbody | PASS 10.82s | `lua bench/benchmarksgame/ports/lua/nbody.lua 5000000` |
| Lua 5.5.1 | spectralnorm | PASS 52.51s | `lua bench/benchmarksgame/ports/lua/spectralnorm.lua 5500` |
| LuaJIT 2.1.1792588164 | binary-trees | PASS 0.81s | `luajit bench/benchmarksgame/ports/lua/binary-trees.lua 16` |
| LuaJIT 2.1.1792588164 | fannkuch | PASS 0.30s | `luajit bench/benchmarksgame/ports/lua/fannkuch.lua 10` |
| LuaJIT 2.1.1792588164 | mandelbrot | PASS 0.47s | `luajit bench/benchmarksgame/ports/lua/mandelbrot.lua 1600` |
| LuaJIT 2.1.1792588164 | nbody | PASS 0.45s | `luajit bench/benchmarksgame/ports/lua/nbody.lua 5000000` |
| LuaJIT 2.1.1792588164 | spectralnorm | PASS 1.46s | `luajit bench/benchmarksgame/ports/lua/spectralnorm.lua 5500` |
| Ruby 4.0.9 | binary-trees | PASS 1.41s | `/opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/binary-trees.rb 16` |
| Ruby 4.0.9 | fannkuch | PASS 8.02s | `/opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/fannkuch.rb 10` |
| Ruby 4.0.9 | mandelbrot | PASS 7.49s | `/opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/mandelbrot.rb 1600` |
| Ruby 4.0.9 | nbody | PASS 25.79s | `/opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/nbody.rb 5000000` |
| Ruby 4.0.9 | spectralnorm | PASS 126.99s | `/opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/spectralnorm.rb 5500` |

## New JavaScript ports

All input-based ports read FASTA from stdin. The input.400000.fa SHA-256 matches the checked-in expected/perf hash. Regex-redux uses JavaScript RegExp rather than Bender PEG. Small and perf output comparisons were both run; fasta and revcomp perf use the checked-in SHA-256, all others use byte comparison.

| Runtime | Program | Size | Result | Invocation (repository root) |
|---|---|---|---|---|
| Node v26.13.0 | fasta | small | PASS 0.08s | `node bench/benchmarksgame/ports/js/fasta.js 1000` |
| Node v26.13.0 | fasta | perf | PASS 0.24s | `node bench/benchmarksgame/ports/js/fasta.js 700000` |
| Node v26.13.0 | revcomp | small | PASS 0.07s | `node bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.1000.fa` |
| Node v26.13.0 | revcomp | perf | PASS 0.28s | `node bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.400000.fa` |
| Node v26.13.0 | k-nucleotide | small | PASS 0.07s | `node bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.1000.fa` |
| Node v26.13.0 | k-nucleotide | perf | PASS 1.01s | `node bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.400000.fa` |
| Node v26.13.0 | regex-redux | small | PASS 0.07s | `node bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.1000.fa` |
| Node v26.13.0 | regex-redux | perf | PASS 0.19s | `node bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.400000.fa` |
| Bun 1.4.3 | fasta | small | PASS 0.01s | `bun bench/benchmarksgame/ports/js/fasta.js 1000` |
| Bun 1.4.3 | fasta | perf | PASS 0.19s | `bun bench/benchmarksgame/ports/js/fasta.js 700000` |
| Bun 1.4.3 | revcomp | small | PASS 0.01s | `bun bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.1000.fa` |
| Bun 1.4.3 | revcomp | perf | PASS 0.12s | `bun bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.400000.fa` |
| Bun 1.4.3 | k-nucleotide | small | PASS 0.01s | `bun bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.1000.fa` |
| Bun 1.4.3 | k-nucleotide | perf | PASS 0.61s | `bun bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.400000.fa` |
| Bun 1.4.3 | regex-redux | small | PASS 0.01s | `bun bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.1000.fa` |
| Bun 1.4.3 | regex-redux | perf | PASS 0.06s | `bun bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.400000.fa` |
| Deno 2.9.8 | fasta | small | PASS 0.08s | `deno run bench/benchmarksgame/ports/js/fasta.js 1000` |
| Deno 2.9.8 | fasta | perf | PASS 0.19s | `deno run bench/benchmarksgame/ports/js/fasta.js 700000` |
| Deno 2.9.8 | revcomp | small | PASS 0.03s | `deno run bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.1000.fa` |
| Deno 2.9.8 | revcomp | perf | PASS 0.22s | `deno run bench/benchmarksgame/ports/js/revcomp.js < bench/benchmarksgame/expected/input.400000.fa` |
| Deno 2.9.8 | k-nucleotide | small | PASS 0.04s | `deno run bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.1000.fa` |
| Deno 2.9.8 | k-nucleotide | perf | PASS 1.01s | `deno run bench/benchmarksgame/ports/js/k-nucleotide.js < bench/benchmarksgame/expected/input.400000.fa` |
| Deno 2.9.8 | regex-redux | small | PASS 0.03s | `deno run bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.1000.fa` |
| Deno 2.9.8 | regex-redux | perf | PASS 0.16s | `deno run bench/benchmarksgame/ports/js/regex-redux.js < bench/benchmarksgame/expected/input.400000.fa` |
