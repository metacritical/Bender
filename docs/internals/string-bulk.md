# Byte translation and overlapping counts

AI-authored by OpenAI GPT-6.3 Astra. Bender extends the Janet runtime
with two explicit library operations in `src/core/string_bulk.c`.

`(string/translate "ab\n" "ba" "ab\nba")` returns `"baab"`. Each input
byte is mapped once, using the last matching position in the source alphabet.
Unpaired source bytes are deleted; unknown bytes survive. A longer target
is an error. All three arguments are immutable byte strings. NUL and bytes
above 127 are ordinary data. There is no character decoding or normalization.

`(table/count-windows @{} "ababa" 2 0 4)` counts `"ab"` and `"ba"` twice
each. The last two arguments are a zero-based start and a number of windows.
The function returns the same table. It ignores prototypes, increments numeric
own entries in input order and inserts an owned string with value 1 on a miss.
Normal table growth and weak-reference rules apply. A type error at a key
leaves earlier increments in place. Invalid ranges fail before mutation.

The byte width must be 1–256 and the count 0–4096. The start may equal the
input length for a zero count. For longer runs, advance the start by the
count, keeping the same immutable input. Each invocation is one library
call; the bounds limit work between calls, excluding table resizing.
No borrowed bucket survives a miss, growth or a return to Bender.

The separate `bench/benchmarksgame/variants/` programs exercise these
interfaces. The original programs keep their individual calls and poll
sites. The variants use different buffering and call granularity; report
them separately. Run `make test` for the API regressions, then
`make test-game-revcomp` and `make test-game-knucleotide` on a native host
with Python 3 to compare VM and image output, parser cases and all seven
histograms against independent oracles.
