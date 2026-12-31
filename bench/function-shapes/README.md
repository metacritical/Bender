# From bytecode to the linked loop

AI-authored structural audit under Pankaj Doharey's direction. The baseline
is the local experiment at `0a58f0594`, not a rebuild or retiming of the
published production binaries. The panel alone enables the existing
recursive FP-count experiment. These are Apple ARM64, Apple Clang 21.0.0
and SBCL 2.6.11 captures.

| Scope | Bender definitions | Bytecode instructions |
|---|---:|---:|
| Nine Benchmark Game applications | 48 | 1,845 |
| Eight-kernel Lisp panel, including closures and harness | 18 | 422 |
| Three numeric loops and their harness | 7 | 123 |
| Upstream microbenchmarks, helpers and extra loop variant | 33 | 852 |
| **Total** | **106** | **3,242** |

The [peer map](peers.tsv) identifies a C and SBCL function or enclosing
caller for each definition where there is comparable work. A dash means
there is no separately identified peer in that arm. In particular, the
Lisp panel has no C peer. A matching peer name does not imply the same
representation, allocation pattern, or instruction count.

`functions.tsv` in the capture joins that map to the **linked** Bender
symbols. `pc-map.tsv` in each workload gives original frame operands, jump
destinations and explicit labels in `image-native/native.c`. Empty label
cells include merged instructions, inlined operations, library calls and
VM code; they are not evidence that an instruction was eliminated. For
63 definitions, all 2,095 words of their generated frame descriptors matched
the analyzer exactly. A descriptor is not required for a C kernel:
spectralnorm's `A` and its wrapper both survived linking. The corpus
includes 272 selected linked Bender symbols, 79 C symbols and 140 named
SBCL function listings across policies, plus two captured closure listings.

## Findings

| Work | Bytecode and linked comparison |
|---|---|
| FASTA | `gen-random` PCs 2, 4, 6 and 12 are multiply, add, remainder and divide. `emit-random` PC 10 calls the selector; PC 13 appends the byte. C's `randomseq` owns the entire draw/search/store loop; its linked body has integer `madd`/`msub`, a threshold comparison and a byte store. LLDB reached Bender `nx_8` and the C remainder instruction. The output is identical, but Bender also maintains a line buffer and batches output. This is a call-boundary and representation candidate; no percentage of elapsed time is assigned to either. |
| K-nucleotide | `count-kmers` PCs 9–15 compute the substring extent, call the string slicer and update the table. The C peer reads bytes into packed integer keys and probes its own table. LLDB reached Bender `nx_2` and the byte load in C `count`. Converting the entire gap into a claimed hash-lookup cost would compare different work. |
| Fannkuch | `count-flips` PCs 16–19 are two reads and two writes. C's linked `main` uses two `ldr w` and two `str w` for the swap. In the N=7 replay Bender entered **`nx_wpo_unboxed_1`** from the caller; a breakpoint on the registered loop strip `nxls_nx_1_14` did not fire. The active helper decodes elements into a bounded `int32_t` array and accounts for the VM's polls and writes. Investigate that path before optimizing the unused strip. |
| Mandelbrot, N-body and spectralnorm | Check the pixel escape test after the update, squared distances before `sqrt`, and the order of products in each dot product. For spectralnorm `A`, PCs 0–8 lower to a call-free linked leaf with four `fadd`, two `fmul` and one `fdiv`; exact scale factors do not need a division instruction. C inlines its coefficient calculation into `main`. Whole-application ratios do not price a single FP instruction. |
| Binary trees, revcomp and regex-redux | Tree construction/checking maps to linked `tree`/`check` in C, but C explicitly walks `drop`; SBCL uses conses. Revcomp's best Lisp puts `emit-bases` inside `game-main`. Regex-redux compares PEG operations, POSIX regex calls and specialized Lisp matching. The application result is comparable, the inner library machine code is not matched. |
| Numeric loops | Reduction retains the ordered FP accumulator. In midpoint the linked C loop uses two `fdiv` and a separate square/add; check the division after exit separately. Swap bytecode PCs 5–7 save the old value and exchange slots; backend moves must preserve the parallel assignment. The C loops do not implement Bender fiber polling; SBCL's reduction listing also contains result boxing outside the loop. |
| Lisp panel | Hash lookup already contains linked `sdiv; msub`; a cold floating remainder is not a demonstrated hot cost. Symbol dispatch (below) has a small removable helper cost. The other six kernels and their executing paths, recovery and prior independent lowerings are described in the [panel study](../spec-lisp-panel/README.md). |
| Microbenchmarks | C's `mandel` contains an `fmadd` under the upstream C build flags; its driver stores a matrix where Bender sums counts. Hex parsing includes formatting and RNG calls. The sort partitions are comparable but array elements and generators differ. Matrix statistics uses different normal generators and temporary lifetimes; the multiplication comparison crosses a library boundary. The extra Bender loop variant returns one ratio rather than both. See the peer map for all helpers and timing adapters. |

All nine small application replays produced byte-identical stdout across
Bender, C, shipped SBCL and best SBCL, including the PBM. The breakpoint
witnesses above are from separate, untimed runs. Other listings are
structural evidence; no all-function execution or cycle census is claimed.

### Isolated symbol identity experiment

For the panel's `symbols` PCs 20–22 and 26–28, the bytecode is load
literal, equality, conditional jump. Declared SBCL loads the interned
symbol and uses `CMP; BEQ`. Baseline Bender calls `bender_equals` for the
two live symbol operands. `BENDER_NATIVE_SYMBOL_IDENTITY=1` checks the
live literal-side slot and compares identity directly. The preceding
`ldc` only nominates the site: the VM may resume at equality with different
values. General equality, abstract comparison and recursive container
equality retain their existing paths. No bytecode, allocation rule or
poll changes.

On Apple M2 Pro, **27.813 → 26.501 ms**, 9/12 paired wins for the symbol
batch. Each block alternated baseline/candidate order over the full panel;
all eight checksums matched. Removing just the two emitted guard blocks
recovered identical baseline C. LLDB stopped at the linked word compare.
The linked entry probe bypassed `ldc` for `eq` and `neq`: symbols,
mixed types, content-equal strings, signed zeros and tuples either gave
VM equality or returned to the original PC with the input slots intact.
The earlier declared SBCL median was 3.926 ms in a different run. This
small opt-in improvement does not close the dispatch/traversal gap.

## Reproduce

Use an ARM64 macOS checkout with Apple Clang (including `lldb` and
`objdump`), Python 3.9+, SBCL, OpenBLAS and the micro C port's pinned
dSFMT 2.2.4. Generate into new directories outside `build/`. The
[dependency script](../micro/panel/fetch-deps.sh) records the source
archive checksum. Pass `--openblas PREFIX` if OpenBLAS is not in the
Homebrew default prefix.

```sh
make clean
make -j8 CC=clang NATIVE_EXECUTORS=1 all build/bender.h
build/bender -v
python3 -B bench/function-shapes/capture.py --dsfmt /path/to/dSFMT --out /path/to/corpus
python3 -B bench/function-shapes/replay.py /path/to/corpus --out /path/to/replay
python3 -B bench/function-shapes/symbols.py --out /path/to/symbol-run
```

The last command also runs as `make CC=clang NATIVE_EXECUTORS=1 test-symbol-identity`.
Keep timing runs separate from builds. Compiler versions can change the
instruction patterns for debugger breakpoints; inspect the new disassembly
before updating a witness.
