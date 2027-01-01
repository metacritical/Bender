# Scanning fixed PEG patterns

The scanner, regression suite and this note are AI-authored by
OpenAI GPT-6.3 Astra.

[`peg.c`](../../src/core/peg.c) initializes the usual `PegCall`, pins the
result and consumes `[start, end)` byte spans from
[`peg_scan.h`](../../src/core/peg_scan.h). The scanner reads the compiled
rules once per search. Nothing is added to a compiled PEG, serialized data
or the public API. `peg/match` and `peg/find` keep their existing paths.
`peg/replace` uses the interpreter and stops after its first match.

## Fixed-width matches

For at least 128 bytes of remaining input, the scanner can build a Shift-And
table for a nonempty literal, byte set, range, sequence of those rules
(including nested sequences), or a top-level choice of equal-width arms.
The sum of the arm widths must fit in 64 bits, one bit per byte position.
For example, `(choice "ab" (* "a" (set "bc")))` uses four bits. An `ab`
match completes both arms and emits one span. All successful arms end at the
same position and have no captures or effects, so this preserves PEG priority.
Unequal widths and choices inside sequences retain ordered interpretation.

For each possible input byte, `masks[byte]` contains the positions accepting
that byte. The active prefixes advance together:

```c
active = ((active << 1) | starts) & masks[byte];
```

Every arm's first bit is set before the byte test, so a shift across arm
boundaries cannot admit a spurious prefix. An active last bit indicates a
full match. `peg/find-all` retains the prefixes for overlapping matches.
`peg/replace-all` clears them and resumes at the end of the match. The table
uses 2 KiB in the call's pinned scratch buffer; the accepted rules never use
that buffer for captures. The scan takes one pass through the input.

The builder allows at most 128 rule visits across the arms and caps recursion
at 16 levels. It also charges the PEG depth budget for each choice or sequence,
including tail children where the interpreter can reuse a level. Falling
back leaves the actual recursion checks and any resulting errors to `peg_rule`.
The limits also bound planning for cyclic grammars and shared subexpressions.

### Filtering candidate starts

On little-endian ARM64 with NEON and GCC or Clang, a search with at least
4096 bytes left can test 16 starts together. This requires one or two arms
with at least four positions per arm that each accept exactly one byte.
Every match must satisfy those four comparisons in at least one arm.
The scanner checks surviving starts in order against **every** position
of the original masks. The last lane must have a complete window in
bounds. After a hit it resumes one byte after the start for overlapping
searches, or at the end for replacements.

If more than four starts survive in a block, or fewer than 16 full
windows remain, Shift-And resumes at the first unchecked start with
empty prefix state. Callback replacements stay outside the filter.
Define `BENDER_PEG_SCALAR` when compiling the runtime to disable the
filter. The AI-authored differential cases cover every lane, NUL and
high bytes, dense prefixes, offsets, both mask endpoints and mutation.

### Short choices

On the same ARM64 targets, if the filter cannot select four singleton
positions, a second plan can handle widths 2–4 and up to eight arms.
It requires at least 4096 remaining bytes. For each column, the accepted
bytes across all arms must fit inside one interval of 64 byte values.
The 64 entries map a byte to the set of arms accepting it. Subtraction
of the minimum byte uses unsigned byte arithmetic: when the minimum is
above 192, the wrapped indices refer only to zero-filled entries past
the largest possible byte. An index of 64 or more returns zero.

For each of 16 complete windows, intersect the arm sets across columns.
A nonempty intersection means at least one **whole arm** matches. Such
starts are consumed in order. A replacement removes every remaining
start before its end, even if that end is beyond the block. `find-all`
removes only the selected start. The tail resumes in Shift-And at the
first untested start. Empty columns, wider intervals and larger choices
keep Shift-And. `BENDER_PEG_SCALAR` also disables this plan and the
16-byte initial search for a nearby delimiter in a string replacement.

## Other paths and effects

- For a single-byte literal, a literal over 64 bytes, or a literal on a short
  input, `memchr` finds possible starts and `memcmp` checks longer matches
  within bounds. For a sequence beginning with a nonempty literal, the scanner
  can skip first-byte mismatches if entering the sequence cannot exhaust the
  depth budget. `peg_rule` still runs at every candidate, including failures,
  unless the entire sequence has a scan plan.
- For `peg/replace-all`, sequences like `(* "<" (any (if-not ">" 1)) ">")`
  can scan directly to the first closing byte. Both delimiters must be
  single-byte literals and the repeated exclusion must match the closer.
  `some` and a single mandatory copy before `any` require nonempty content.
  An empty pair in those cases resumes the search at the second byte,
  which matters when both delimiters are the same.
- Other rules use the usual per-position reset and interpreter. The normalized
  start can equal the input length. A match is attempted only before the end;
  a zero-width replacement advances the search one byte and leaves that byte
  available to copy. The output includes the untouched prefix and suffix.
- For `(peg/replace-all '(any P) "" text)` only, a complete fixed scan of
  `P` may replace the repetition after charging its depth. Deleting a maximal
  run equals deleting each adjacent match. A zero-width match contributes
  zero bytes and preserves the next input byte. This requires a pure,
  nonempty child and a literal empty string substitution. Captures, effects,
  callback replacements and partial plans keep the original repetition.
- String replacements reuse the pinned immutable bytes and length.
  Output capacity checks and growth follow the same prefix and substitution
  pushes, including empty and one-byte substitutions. Other replacements
  still go through `bender_text_substitution` at every match. No future
  matches are queued across a callback, so edits to later bytes of an input
  buffer are visible when scanning resumes. Edits must preserve the buffer's
  storage and length. Only `find-all` and string substitutions can allocate
  the mask table. A callback error can bypass normal working-set cleanup;
  excluding callbacks keeps that table out of the affected working set.

## Verification

[`test/suite-peg-scan.ben`](../../test/suite-peg-scan.ben) compares compiled,
marshaled PEGs with equivalent `drop`-wrapped rules that force interpretation.
It also checks binary sets, overlap, offsets, nullable rules, recursion,
failed match-time effects, in-place edits and collection by a resumer
while a replacement callback is suspended.
From a clean qualification checkout, run sequentially:

```sh
make clean
make build/bender
build/bender -v
BENDER_NO_PROFILE=1 build/bender test/suite-peg-scan.ben
make test
export BENDER_NO_PROFILE=1
build/bender bench/benchmarksgame/fasta.ben 1000 | build/bender bench/benchmarksgame/regex-redux.ben
```

Compare the entire last command's output with the baseline for the same input.
